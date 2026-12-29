#include <wgpu_app.hpp>
#include <file_utils.hpp>
#include <image_utils.hpp>
#include <msdf_loader.hpp>
#include <math/affine.hpp>
#include <math/aliases.hpp>
#include <math/projection.hpp>

#include <webgpu.h>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

static std::filesystem::path const projectRoot = PROJECT_ROOT;

struct Vertex {
    math::vector2f position;
    math::vector2f texcoord;
};

struct Immediates {
    math::matrix4f transform;
    float sdfScale;
};

WGPUShaderModule createShaderModule(WGPUDevice device, std::filesystem::path const & path) {
    auto const source = loadFile(path);

    WGPUShaderSourceWGSL shaderSourceWGSL = WGPU_SHADER_SOURCE_WGSL_INIT;
    shaderSourceWGSL.code = {source.data(), source.size()};

    WGPUShaderModuleDescriptor shaderModuleDescriptor = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    shaderModuleDescriptor.nextInChain = &shaderSourceWGSL.chain;

    return wgpuDeviceCreateShaderModule(device, &shaderModuleDescriptor);
}

WGPUBindGroupLayout createBindGroupLayout(WGPUDevice device) {
    WGPUBindGroupLayoutEntry entries[2] = {
        WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT,
    };
    entries[0].binding = 0;
    entries[0].visibility = WGPUShaderStage_Fragment;
    entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    entries[0].texture.sampleType = WGPUTextureSampleType_Float;
    entries[1].binding = 1;
    entries[1].visibility = WGPUShaderStage_Fragment;
    entries[1].sampler.type = WGPUSamplerBindingType_Filtering;

    WGPUBindGroupLayoutDescriptor descriptor = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    descriptor.entries = entries;
    descriptor.entryCount = std::size(entries);
    return wgpuDeviceCreateBindGroupLayout(device, &descriptor);
}

WGPUBindGroup createBindGroup(WGPUDevice device, WGPUBindGroupLayout bindGroupLayout,
        WGPUTextureView textureView, WGPUSampler sampler) {
    WGPUBindGroupEntry entries[2] = {WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT};
    entries[0].binding = 0;
    entries[0].textureView = textureView;
    entries[1].binding = 1;
    entries[1].sampler = sampler;

    WGPUBindGroupDescriptor descriptor = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    descriptor.layout = bindGroupLayout;
    descriptor.entries = entries;
    descriptor.entryCount = std::size(entries);
    return wgpuDeviceCreateBindGroup(device, &descriptor);
}

WGPUTexture loadTexture(WGPUDevice device, WGPUQueue queue, std::filesystem::path const & path) {
    std::vector<Image> mipmaps;
    mipmaps.push_back(loadImage(path));

    if (!mipmaps.front().pixels)
        throw std::runtime_error("failed to load texture: " + path.string());

    while (mipmaps.back().width > 1 && mipmaps.back().height > 1) {
        mipmaps.push_back(downsample(mipmaps.back()));
    }

    WGPUTextureDescriptor textureDescriptor = WGPU_TEXTURE_DESCRIPTOR_INIT;
    textureDescriptor.usage = WGPUTextureUsage_CopyDst | WGPUTextureUsage_TextureBinding;
    textureDescriptor.dimension = WGPUTextureDimension_2D;
    textureDescriptor.size = {mipmaps.front().width, mipmaps.front().height, 1};
    textureDescriptor.format = WGPUTextureFormat_RGBA8Unorm;
    textureDescriptor.mipLevelCount = mipmaps.size();
    WGPUTexture texture = wgpuDeviceCreateTexture(device, &textureDescriptor);

    for (std::uint32_t level = 0; level < mipmaps.size(); ++level) {
        Image const & image = mipmaps[level];

        WGPUTexelCopyTextureInfo texelCopy {
            .texture = texture,
            .mipLevel = level,
            .origin = {0, 0, 0},
            .aspect = WGPUTextureAspect_All,
        };
        WGPUTexelCopyBufferLayout bufferLayout {
            .offset = 0,
            .bytesPerRow = image.width * 4,
            .rowsPerImage = image.height,
        };
        WGPUExtent3D writeSize{image.width, image.height, 1};
        wgpuQueueWriteTexture(queue, &texelCopy, image.pixels.get(), image.width * image.height * 4, &bufferLayout, &writeSize);
    }

    return texture;
}

WGPURenderPipeline createPipeline(WGPUDevice device, WGPUShaderModule shaderModule, WGPUTextureFormat surfaceFormat, WGPUBindGroupLayout bindGroupLayout) {
    WGPUPipelineLayoutDescriptor pipelineLayoutDescriptor = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pipelineLayoutDescriptor.bindGroupLayoutCount = 1;
    pipelineLayoutDescriptor.bindGroupLayouts = &bindGroupLayout;
    pipelineLayoutDescriptor.immediateSize = sizeof(Immediates);
    WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDescriptor);

    WGPUVertexAttribute attributes[] = {WGPU_VERTEX_ATTRIBUTE_INIT, WGPU_VERTEX_ATTRIBUTE_INIT,};
    attributes[0].format = WGPUVertexFormat_Float32x2;
    attributes[0].offset = offsetof(Vertex, position);
    attributes[0].shaderLocation = 0;
    attributes[1].format = WGPUVertexFormat_Float32x2;
    attributes[1].offset = offsetof(Vertex, texcoord);
    attributes[1].shaderLocation = 1;

    WGPUVertexBufferLayout vertexLayout = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
    vertexLayout.arrayStride = sizeof(Vertex);
    vertexLayout.attributeCount = std::size(attributes);
    vertexLayout.attributes = attributes;

    WGPUColorTargetState colorTargetState = WGPU_COLOR_TARGET_STATE_INIT;
    colorTargetState.format = surfaceFormat;
    colorTargetState.writeMask = WGPUColorWriteMask_All;

    WGPUBlendState blendState = WGPU_BLEND_STATE_INIT;
    blendState.color.srcFactor = WGPUBlendFactor_SrcAlpha;
    blendState.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    blendState.color.operation = WGPUBlendOperation_Add;
    blendState.alpha.srcFactor = WGPUBlendFactor_One;
    blendState.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
    blendState.alpha.operation = WGPUBlendOperation_Add;
    colorTargetState.blend = &blendState;

    WGPUFragmentState fragmentState = WGPU_FRAGMENT_STATE_INIT;
    fragmentState.module = shaderModule;
    fragmentState.entryPoint = {"fragmentMain", WGPU_STRLEN};
    fragmentState.targetCount = 1;
    fragmentState.targets = &colorTargetState;

    WGPURenderPipelineDescriptor renderPipelineDescriptor = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    renderPipelineDescriptor.layout = pipelineLayout;
    renderPipelineDescriptor.vertex.module = shaderModule;
    renderPipelineDescriptor.vertex.entryPoint = {"vertexMain", WGPU_STRLEN};
    renderPipelineDescriptor.vertex.buffers = &vertexLayout;
    renderPipelineDescriptor.vertex.bufferCount = 1;
    renderPipelineDescriptor.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    renderPipelineDescriptor.fragment = &fragmentState;
    WGPURenderPipeline renderPipeline = wgpuDeviceCreateRenderPipeline(device, &renderPipelineDescriptor);
    wgpuPipelineLayoutRelease(pipelineLayout);
    return renderPipeline;
}

std::vector<Vertex> buildTextVertices(const std::string& text, const MsdfFont& font, const math::vector2f& atlasSize) {
    std::vector<Vertex> vertices;
    vertices.reserve(text.size() * 6);
    math::vector2f pen{0.f, 0.f};

    for (const char* cursor = text.c_str(); *cursor;) {
        const auto it = font.glyphs.find(SDL_StepUTF8(&cursor, nullptr));
        if (it == font.glyphs.end())
            continue;

        const auto& glyph = it->second;
        const math::vector2f size{glyph.width, glyph.height};
        const auto min = pen + math::vector2f{glyph.xOffset, glyph.yOffset};
        const auto max = min + size;

        const math::vector2f origin{glyph.x, glyph.y};
        const auto uvMin = origin / atlasSize;
        const auto uvMax = (origin + size) / atlasSize;

        const Vertex topLeft{min, uvMin};
        const Vertex topRight{{max.x(), min.y()}, {uvMax.x(), uvMin.y()}};
        const Vertex bottomLeft{{min.x(), max.y()}, {uvMin.x(), uvMax.y()}};
        const Vertex bottomRight{max, uvMax};

        vertices.insert(vertices.end(), {
            topLeft, topRight, bottomLeft,
            topRight, bottomRight, bottomLeft,
        });
        pen.x() += glyph.advance;
    }

    return vertices;
}

math::vector2f findTextCenter(const std::vector<Vertex>& vertices) {
    if (vertices.empty())
        return {};

    auto bounds = math::box2f::null();
    for (const auto& vertex : vertices) {
        bounds |= vertex.position;
    }

    return math::center(bounds);
}

std::uint32_t uploadVertices(WGPUDevice device, WGPUQueue queue, WGPUBuffer& buffer, const std::vector<Vertex>& vertices) {
    if (vertices.empty())
        return 0;

    const auto byteSize = vertices.size() * sizeof(Vertex);
    if (!buffer || byteSize > wgpuBufferGetSize(buffer)) {
        if (buffer)
            wgpuBufferRelease(buffer);

        WGPUBufferDescriptor descriptor = WGPU_BUFFER_DESCRIPTOR_INIT;
        descriptor.size = byteSize;
        descriptor.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        buffer = wgpuDeviceCreateBuffer(device, &descriptor);
    }

    wgpuQueueWriteBuffer(queue, buffer, 0, vertices.data(), byteSize);
    return static_cast<std::uint32_t>(vertices.size());
}

int main() try {
    WgpuApp app("Practice15", 1280, 720, true);

    WGPUBindGroupLayout bindGroupLayout = createBindGroupLayout(app.device());
    WGPUShaderModule shaderModule = createShaderModule(app.device(), projectRoot / "shader.wgsl");
    WGPURenderPipeline renderPipeline = createPipeline(app.device(), shaderModule, app.surfaceFormat(), bindGroupLayout);

    WGPUBuffer vertexBuffer = nullptr;
    std::uint32_t vertexCount = 0;

    WGPUSamplerDescriptor samplerDescriptor = WGPU_SAMPLER_DESCRIPTOR_INIT;
    samplerDescriptor.addressModeU = WGPUAddressMode_Repeat;
    samplerDescriptor.addressModeV = WGPUAddressMode_Repeat;
    samplerDescriptor.addressModeW = WGPUAddressMode_Repeat;
    samplerDescriptor.magFilter = WGPUFilterMode_Linear;
    samplerDescriptor.minFilter = WGPUFilterMode_Linear;
    samplerDescriptor.mipmapFilter = WGPUMipmapFilterMode_Linear;
    WGPUSampler linearSampler = wgpuDeviceCreateSampler(app.device(), &samplerDescriptor);

    auto const font = loadMsdfFont(projectRoot / "font/font-msdf.json");
    WGPUTexture fontTexture = loadTexture(app.device(), app.queue(), font.texturePath);

    const math::vector2f atlasSize{
        wgpuTextureGetWidth(fontTexture),
        wgpuTextureGetHeight(fontTexture),
    };

    WGPUTextureView textureView = wgpuTextureCreateView(fontTexture, nullptr);
    WGPUBindGroup bindGroup = createBindGroup(app.device(), bindGroupLayout, textureView, linearSampler);

    std::string text = "Hello, world!";
    math::vector2f textCenter{};
    bool textChanged = true;
    app.startTextInput();

    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_EVENT_QUIT:
                running = false;
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                app.resize(event.window.data1, event.window.data2);
                break;
            case SDL_EVENT_KEY_DOWN:
                if (event.key.key == SDLK_BACKSPACE && !text.empty()) {
                    char const * end = text.data() + text.size();
                    SDL_StepBackUTF8(text.data(), &end);
                    text.resize(end - text.data());
                    textChanged = true;
                }
                break;
            case SDL_EVENT_TEXT_INPUT:
                text.append(event.text.text);
                textChanged = true;
                break;
            }
        }

        if (!running)
            break;

        std::optional<WGPUSurfaceTexture> surfaceTexture = app.beginFrame();
        if (!surfaceTexture)
            continue;

        if (textChanged) {
            const auto vertices = buildTextVertices(text, font, atlasSize);
            textCenter = findTextCenter(vertices);
            vertexCount = uploadVertices(app.device(), app.queue(), vertexBuffer, vertices);
            textChanged = false;
        }

        WGPUTextureView targetView = wgpuTextureCreateView(surfaceTexture->texture, nullptr);
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(app.device(), nullptr);

        WGPURenderPassColorAttachment colorAttachment = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        colorAttachment.view = targetView;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {0.8, 0.8, 1.0, 0.0};

        WGPURenderPassDescriptor renderPassDescriptor = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        renderPassDescriptor.colorAttachmentCount = 1;
        renderPassDescriptor.colorAttachments = &colorAttachment;
        WGPURenderPassEncoder renderPass = wgpuCommandEncoderBeginRenderPass(encoder, &renderPassDescriptor);

        wgpuRenderPassEncoderSetPipeline(renderPass, renderPipeline);
        wgpuRenderPassEncoderSetBindGroup(renderPass, 0, bindGroup, 0, nullptr);

        const float halfWidth = app.width() / 2.f;
        const float halfHeight = app.height() / 2.f;
        const auto projection = math::orthographic(-halfWidth, halfWidth, halfHeight, -halfHeight, 0.f, 1.f);
        const auto transform = projection
            * math::scale(math::vector3f{5.f, 5.f, 1.f})
            * math::translation(-math::append_zero(textCenter));

        const Immediates immediates{math::transpose(transform), font.sdfScale};
        wgpuRenderPassEncoderSetImmediates(renderPass, 0, &immediates, sizeof(immediates));

        if (vertexCount > 0) {
            wgpuRenderPassEncoderSetVertexBuffer(renderPass, 0, vertexBuffer, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderDraw(renderPass, vertexCount, 1, 0, 0);
        }

        wgpuRenderPassEncoderEnd(renderPass);
        wgpuRenderPassEncoderRelease(renderPass);

        WGPUCommandBuffer commandBuffer = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(app.queue(), 1, &commandBuffer);
        wgpuCommandBufferRelease(commandBuffer);
        wgpuSurfacePresent(app.surface());

        wgpuTextureViewRelease(targetView);
        wgpuTextureRelease(surfaceTexture->texture);
    }

    app.stopTextInput();
    if (vertexBuffer) {
        wgpuBufferRelease(vertexBuffer);
    }
    wgpuBindGroupRelease(bindGroup);
    wgpuTextureViewRelease(textureView);
    wgpuTextureRelease(fontTexture);
    wgpuSamplerRelease(linearSampler);
    wgpuRenderPipelineRelease(renderPipeline);
    wgpuShaderModuleRelease(shaderModule);
    wgpuBindGroupLayoutRelease(bindGroupLayout);
} catch (const std::exception & e) {
    std::cerr << "error: " << e.what() << std::endl;
    return EXIT_FAILURE;
}
