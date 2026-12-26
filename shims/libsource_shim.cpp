/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * libsource.so, the camera source of the IMS video call service, is built against the Android 14
 * libgui. Since then
 *  - IGraphicBufferConsumer stopped being a binder interface, which moved every virtual function and
 *    turned RefBase into a non-virtual base,
 *  - IGraphicBufferConsumer::releaseBuffer() lost its EGL arguments,
 *  - ConsumerListener gained virtual functions that the source does not implement,
 *  - BufferItem grew, while the source keeps instances of it on its stack and in its own objects.
 *
 * Provide the Android 14 interfaces and translate to the current ones. The blob imports
 * android::LegacyItem and android::LegacyQueue in place of android::BufferItem and
 * android::BufferQueue::createBufferQueue(), so that no other library is affected.
 */

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <binder/IBinder.h>
#include <gui/BufferItem.h>
#include <gui/BufferQueue.h>
#include <gui/IConsumerListener.h>
#include <gui/IGraphicBufferConsumer.h>
#include <gui/IGraphicBufferProducer.h>
#include <gui/OccupancyTracker.h>
#include <ui/Fence.h>
#include <ui/FenceTime.h>
#include <ui/GraphicBuffer.h>
#include <utils/NativeHandle.h>
#include <utils/RefBase.h>
#include <utils/String16.h>
#include <utils/String8.h>

namespace android {

// android::BufferItem of Android 14, with the members that MediaTek appended to it. libsource.so only
// copies the latter.
class LegacyItem {
  public:
    LegacyItem();
    ~LegacyItem();

    void set(const BufferItem& item);

    sp<GraphicBuffer> mGraphicBuffer;
    sp<Fence> mFence;
    std::shared_ptr<FenceTime> mFenceTime;
    Rect mCrop;
    uint32_t mTransform;
    uint32_t mScalingMode;
    int64_t mTimestamp;
    bool mIsAutoTimestamp;
    android_dataspace mDataSpace;
    HdrMetadata mHdrMetadata;
    uint64_t mFrameNumber;
    int mSlot;
    bool mIsDroppable;
    bool mAcquireCalled;
    bool mTransformToDisplayInverse;
    Region mSurfaceDamage;
    bool mAutoRefresh;
    bool mQueuedBuffer;
    bool mIsStale;
    int mApi;
    uint32_t mReserved[3] = {};
};

// The layout that is compiled into libsource.so.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
static_assert(sizeof(LegacyItem) == 296);
static_assert(offsetof(LegacyItem, mGraphicBuffer) == 0);
static_assert(offsetof(LegacyItem, mFence) == 8);
static_assert(offsetof(LegacyItem, mTimestamp) == 56);
static_assert(offsetof(LegacyItem, mFrameNumber) == 152);
static_assert(offsetof(LegacyItem, mSlot) == 160);
static_assert(offsetof(LegacyItem, mSurfaceDamage) == 168);
static_assert(offsetof(LegacyItem, mAutoRefresh) == 272);
#pragma clang diagnostic pop

LegacyItem::LegacyItem() {
    set(BufferItem());
}

LegacyItem::~LegacyItem() = default;

void LegacyItem::set(const BufferItem& item) {
    mGraphicBuffer = item.mGraphicBuffer;
    mFence = item.mFence;
    mFenceTime = item.mFenceTime;
    mCrop = item.mCrop;
    mTransform = item.mTransform;
    mScalingMode = item.mScalingMode;
    mTimestamp = item.mTimestamp;
    mIsAutoTimestamp = item.mIsAutoTimestamp;
    mDataSpace = item.mDataSpace;
    mHdrMetadata = item.mHdrMetadata;
    mFrameNumber = item.mFrameNumber;
    mSlot = item.mSlot;
    mIsDroppable = item.mIsDroppable;
    mAcquireCalled = item.mAcquireCalled;
    mTransformToDisplayInverse = item.mTransformToDisplayInverse;
    mSurfaceDamage = item.mSurfaceDamage;
    mAutoRefresh = item.mAutoRefresh;
    mQueuedBuffer = item.mQueuedBuffer;
    mIsStale = item.mIsStale;
    mApi = item.mApi;
}

namespace {

// Hides the source from the listener functions that Android 14 did not have.
class LegacyListener : public IConsumerListener {
  public:
    explicit LegacyListener(const sp<IConsumerListener>& listener) : mListener(listener) {}

    void onFrameAvailable(const BufferItem& item) override { mListener->onFrameAvailable(item); }
    void onBuffersReleased() override { mListener->onBuffersReleased(); }
    void onSidebandStreamChanged() override { mListener->onSidebandStreamChanged(); }

  private:
    const sp<IConsumerListener> mListener;
};

// android::IGraphicBufferConsumer of Android 14, including the virtual functions that it inherited
// from IInterface. The order of the functions is what libsource.so relies on.
class LegacyConsumer : public virtual RefBase {
  public:
    explicit LegacyConsumer(const sp<IGraphicBufferConsumer>& consumer) : mConsumer(consumer) {}

  protected:
    ~LegacyConsumer() override {}

  public:
    virtual IBinder* onAsBinder() { return nullptr; }

    virtual const String16& getInterfaceDescriptor() const {
        static const String16 descriptor("android.gui.IGraphicBufferConsumer");
        return descriptor;
    }

    virtual status_t acquireBuffer(LegacyItem* buffer, nsecs_t presentWhen,
                                   uint64_t maxFrameNumber) {
        BufferItem item;
        const status_t status = mConsumer->acquireBuffer(&item, presentWhen, maxFrameNumber);
        if (status == NO_ERROR) {
            buffer->set(item);
        }
        return status;
    }

    virtual status_t detachBuffer(int slot) { return mConsumer->detachBuffer(slot); }

    virtual status_t attachBuffer(int* outSlot, const sp<GraphicBuffer>& buffer) {
        return mConsumer->attachBuffer(outSlot, buffer);
    }

    virtual status_t releaseBuffer(int slot, uint64_t frameNumber, EGLDisplay /*display*/,
                                   EGLSyncKHR /*fence*/, const sp<Fence>& releaseFence) {
        return mConsumer->releaseBuffer(slot, frameNumber, releaseFence);
    }

    virtual status_t consumerConnect(const sp<IConsumerListener>& consumer, bool controlledByApp) {
        if (consumer == nullptr) {
            return BAD_VALUE;
        }
        return mConsumer->consumerConnect(sp<LegacyListener>::make(consumer), controlledByApp);
    }

    virtual status_t consumerDisconnect() { return mConsumer->consumerDisconnect(); }

    virtual status_t getReleasedBuffers(uint64_t* slotMask) {
        return mConsumer->getReleasedBuffers(slotMask);
    }

    virtual status_t setDefaultBufferSize(uint32_t w, uint32_t h) {
        return mConsumer->setDefaultBufferSize(w, h);
    }

    virtual status_t setMaxBufferCount(int bufferCount) {
        return mConsumer->setMaxBufferCount(bufferCount);
    }

    virtual status_t setMaxAcquiredBufferCount(int maxAcquiredBuffers) {
        return mConsumer->setMaxAcquiredBufferCount(maxAcquiredBuffers);
    }

    virtual status_t setConsumerName(const String8& name) {
        return mConsumer->setConsumerName(name);
    }

    virtual status_t setDefaultBufferFormat(PixelFormat defaultFormat) {
        return mConsumer->setDefaultBufferFormat(defaultFormat);
    }

    virtual status_t setDefaultBufferDataSpace(android_dataspace defaultDataSpace) {
        return mConsumer->setDefaultBufferDataSpace(defaultDataSpace);
    }

    virtual status_t setConsumerUsageBits(uint64_t usage) {
        return mConsumer->setConsumerUsageBits(usage);
    }

    virtual status_t setConsumerIsProtected(bool isProtected) {
        return mConsumer->setConsumerIsProtected(isProtected);
    }

    virtual status_t setTransformHint(uint32_t hint) { return mConsumer->setTransformHint(hint); }

    virtual status_t getSidebandStream(sp<NativeHandle>* outStream) const {
        return mConsumer->getSidebandStream(outStream);
    }

    virtual status_t getOccupancyHistory(bool forceFlush,
                                         std::vector<OccupancyTracker::Segment>* outHistory) {
        return mConsumer->getOccupancyHistory(forceFlush, outHistory);
    }

    virtual status_t discardFreeBuffers() { return mConsumer->discardFreeBuffers(); }

    virtual status_t dumpState(const String8& prefix, String8* outResult) const {
        return mConsumer->dumpState(prefix, outResult);
    }

  private:
    const sp<IGraphicBufferConsumer> mConsumer;
};

}  // namespace

class LegacyQueue {
  public:
    // outConsumer receives a LegacyConsumer, which only libsource.so may use.
    static void createBufferQueue(sp<IGraphicBufferProducer>* outProducer,
                                  sp<IGraphicBufferConsumer>* outConsumer,
                                  bool consumerIsSurfaceFlinger);
};

void LegacyQueue::createBufferQueue(sp<IGraphicBufferProducer>* outProducer,
                                    sp<IGraphicBufferConsumer>* outConsumer,
                                    bool consumerIsSurfaceFlinger) {
    sp<IGraphicBufferConsumer> consumer;
    BufferQueue::createBufferQueue(outProducer, &consumer, consumerIsSurfaceFlinger);
    *reinterpret_cast<sp<LegacyConsumer>*>(outConsumer) = sp<LegacyConsumer>::make(consumer);
}

}  // namespace android
