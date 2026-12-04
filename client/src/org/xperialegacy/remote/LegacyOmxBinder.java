package org.xperialegacy.remote;

import android.os.Binder;
import android.os.IBinder;
import android.os.Parcel;
import android.util.Log;

/** Read-only capability test plus a bounded allocate/free of one Loaded OMX node. */
final class LegacyOmxBinder {
    private static final String TAG = "XperiaRemote";
    private static final String MEDIA = "android.media.IMediaPlayerService";
    private static final String OMX = "android.hardware.IOMX";
    private static final String AVC = "OMX.qcom.video.decoder.avc";
    // Transaction ordering is from the Gingerbread AOSP stubs, tested on this firmware.
    private static final int GET_OMX = IBinder.FIRST_CALL_TRANSACTION + 6;
    private static final int LIST_NODES = IBinder.FIRST_CALL_TRANSACTION + 2;
    private static final int ALLOCATE_NODE = IBinder.FIRST_CALL_TRANSACTION + 3;
    private static final int FREE_NODE = IBinder.FIRST_CALL_TRANSACTION + 4;

    private LegacyOmxBinder() { }

    static void probe() {
        try {
            IBinder service = (IBinder)Class.forName("android.os.ServiceManager")
                .getMethod("getService", String.class).invoke(null, "media.player");
            if (service == null) return;
            IBinder omx = getOmx(service);
            if (omx == null || !OMX.equals(omx.getInterfaceDescriptor())) {
                Log.i(TAG, "binder_omx unavailable");
                return;
            }
            int nodes = countNodes(omx);
            Log.i(TAG, "binder_omx nodes=" + nodes);
            if (nodes > 0) checkNode(omx);
        } catch (Exception error) {
            Log.i(TAG, "binder_omx error=" + error.getClass().getSimpleName());
        }
    }

    private static IBinder getOmx(IBinder service) throws Exception {
        Parcel request = Parcel.obtain(), reply = Parcel.obtain();
        try {
            request.writeInterfaceToken(MEDIA);
            return service.transact(GET_OMX, request, reply, 0) ? reply.readStrongBinder() : null;
        } finally {
            request.recycle();
            reply.recycle();
        }
    }

    private static int countNodes(IBinder omx) throws Exception {
        Parcel request = Parcel.obtain(), reply = Parcel.obtain();
        try {
            request.writeInterfaceToken(OMX);
            if (!omx.transact(LIST_NODES, request, reply, 0) || reply.dataAvail() < 4) return -1;
            int count = reply.readInt();
            return count > 0 && count < 256 ? count : -1;
        } finally {
            request.recycle();
            reply.recycle();
        }
    }

    private static void checkNode(IBinder omx) throws Exception {
        Parcel request = Parcel.obtain(), reply = Parcel.obtain();
        // This probe never moves beyond Loaded or requests buffers/callbacks.
        Binder observer = new Binder();
        observer.attachInterface(null, "android.hardware.IOMXObserver");
        try {
            request.writeInterfaceToken(OMX);
            putAsciiCString(request, AVC);
            request.writeStrongBinder(observer);
            if (!omx.transact(ALLOCATE_NODE, request, reply, 0) || reply.dataAvail() < 4) return;
            int status = reply.readInt();
            Log.i(TAG, "binder_omx allocation_status=" + status);
            if (status == 0 && reply.dataAvail() >= 4) freeNode(omx, reply.readInt());
        } finally {
            request.recycle();
            reply.recycle();
        }
    }

    private static void freeNode(IBinder omx, int node) throws Exception {
        Parcel request = Parcel.obtain(), reply = Parcel.obtain();
        try {
            request.writeInterfaceToken(OMX);
            request.writeInt(node);
            if (omx.transact(FREE_NODE, request, reply, 0) && reply.dataAvail() >= 4) {
                Log.i(TAG, "binder_omx free_status=" + reply.readInt());
            }
        } finally {
            request.recycle();
            reply.recycle();
        }
    }

    // C++ Parcel.writeCString writes raw ASCII including NUL, aligned to 4 bytes.
    private static void putAsciiCString(Parcel parcel, String value) {
        for (int base = 0; base <= value.length(); base += 4) {
            int word = 0;
            for (int index = 0; index < 4 && base + index < value.length(); index++) {
                word |= (value.charAt(base + index) & 127) << (index * 8);
            }
            parcel.writeInt(word);
        }
    }
}
