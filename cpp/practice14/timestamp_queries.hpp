#pragma once

#include <wgpu.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <iostream>

struct QueryData {
    static constexpr auto size = 2 * sizeof(std::uint64_t);

    WGPUPassTimestampWrites timestamps = WGPU_PASS_TIMESTAMP_WRITES_INIT;
    WGPUBuffer resolveBuffer;
    WGPUBuffer mapBuffer;
    float timestampPeriod;
    std::atomic<bool> busy = false;

    QueryData(WGPUDevice device, WGPUQueue queue) {
        timestampPeriod = wgpuQueueGetTimestampPeriod(queue);

        WGPUQuerySetDescriptor query = WGPU_QUERY_SET_DESCRIPTOR_INIT;
        query.type = WGPUQueryType_Timestamp;
        query.count = 2;
        timestamps.querySet = wgpuDeviceCreateQuerySet(device, &query);
        timestamps.beginningOfPassWriteIndex = 0;
        timestamps.endOfPassWriteIndex = 1;

        WGPUBufferDescriptor buffer = WGPU_BUFFER_DESCRIPTOR_INIT;
        buffer.size = size;
        buffer.usage = WGPUBufferUsage_QueryResolve | WGPUBufferUsage_CopySrc;
        resolveBuffer = wgpuDeviceCreateBuffer(device, &buffer);
        buffer.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
        mapBuffer = wgpuDeviceCreateBuffer(device, &buffer);
    }

    ~QueryData() {
        wgpuBufferRelease(mapBuffer);
        wgpuBufferRelease(resolveBuffer);
        wgpuQuerySetRelease(timestamps.querySet);
    }

    void resolve(WGPUCommandEncoder encoder) {
        wgpuCommandEncoderResolveQuerySet(encoder, timestamps.querySet, 0, 2, resolveBuffer, 0);
        wgpuCommandEncoderCopyBufferToBuffer(encoder, resolveBuffer, 0, mapBuffer, 0, size);
    }

    void read() {
        WGPUBufferMapCallbackInfo callback = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
        callback.mode = WGPUCallbackMode_AllowSpontaneous;
        callback.userdata1 = this;

        callback.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void* data, void*) {
            auto& query = *static_cast<QueryData*>(data);

            if (status == WGPUMapAsyncStatus_Success) {
                const auto* times = static_cast<const std::uint64_t*>(
                    wgpuBufferGetConstMappedRange(query.mapBuffer, 0, size));

                const double ms = (times[1] - times[0]) * double(query.timestampPeriod) / 1e6;
                std::cout << ms << " ms\n";

                wgpuBufferUnmap(query.mapBuffer);
            } else {
                std::cerr << "Failed to read GPU timestamps\n";
            }

            query.busy = false;
        };

        wgpuBufferMapAsync(mapBuffer, WGPUMapMode_Read, 0, size, callback);
    }
};

struct QueryPool {
    WGPUDevice device;
    WGPUQueue queue;
    std::deque<QueryData> queries; // to not invalidate ptrs

    QueryData& acquire() {
        wgpuDevicePoll(device, false, nullptr);

        for (auto& query : queries) {
            if (query.busy) continue;
            query.busy = true;
            return query;
        }

        auto& query = queries.emplace_back(device, queue);
        query.busy = true;
        return query;
    }

    ~QueryPool() {
        wgpuDevicePoll(device, true, nullptr);
    }
};
