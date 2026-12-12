package org.magsense.studio;

import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.hardware.usb.UsbConstants;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbDeviceConnection;
import android.hardware.usb.UsbEndpoint;
import android.hardware.usb.UsbInterface;
import android.hardware.usb.UsbManager;
import android.os.Build;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * Pure Android UsbManager CDC-ACM Host bridge for Megnito Rev 2.0 (STM32G431CB).
 * Handles USB enumeration, permission prompts, CDC-ACM line coding (115200 8N1, DTR=1/RTS=0),
 * background bulk IN streaming into native JNI, bulk OUT writes, and attach/detach events.
 */
public final class MagSenseUsbBridge {

    public static final int STM_VID = 0x0483;     // 1155
    public static final int STM_VCP_PID = 0x5740; // 22336

    private static final String ACTION_USB_PERMISSION = "org.magsense.studio.USB_PERMISSION";

    // USB CDC-ACM Class Requests (USB CDC PSTN120)
    private static final int USB_RT_CDC_HOST_TO_IFACE =
            UsbConstants.USB_DIR_OUT | UsbConstants.USB_TYPE_CLASS | 0x01; // 0x21
    private static final int CDC_SET_LINE_CODING = 0x20;
    private static final int CDC_SET_CONTROL_LINE_STATE = 0x22;
    private static final int DEFAULT_BAUD_RATE = 115200;
    private static final int CONTROL_TIMEOUT_MS = 500;
    private static final int READ_TIMEOUT_MS = 100;
    private static final int WRITE_TIMEOUT_MS = 250;

    private static final Object STATE_LOCK = new Object();
    private static final Object WRITE_LOCK = new Object();

    private static Context sAppContext;
    private static boolean sReceiverRegistered = false;

    private static UsbDevice sActiveDevice;
    private static UsbDevice sPendingPermissionDevice;
    private static boolean sOpenOnPermission = false;
    private static UsbDeviceConnection sConnection;
    private static UsbInterface sControlInterface;
    private static UsbInterface sDataInterface;
    private static UsbEndpoint sInEndpoint;
    private static UsbEndpoint sOutEndpoint;
    private static volatile boolean sRunning = false;
    private static Thread sReaderThread;

    private static native void nativeOnUsbData(byte[] data);
    private static native void nativeOnUsbState(boolean connected, String statusText);

    private MagSenseUsbBridge() {
    }

    private static final BroadcastReceiver USB_RECEIVER = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            if (intent == null || intent.getAction() == null) {
                return;
            }
            final String action = intent.getAction();
            final UsbDevice device = extractUsbDevice(intent);

            if (ACTION_USB_PERMISSION.equals(action)) {
                final boolean granted = intent.getBooleanExtra(UsbManager.EXTRA_PERMISSION_GRANTED, false);
                UsbDevice target = null;
                boolean shouldOpen = false;
                synchronized (STATE_LOCK) {
                    if (device != null && sPendingPermissionDevice != null
                            && device.getDeviceId() == sPendingPermissionDevice.getDeviceId()) {
                        target = device;
                    } else if (device != null) {
                        target = device;
                    } else {
                        target = sPendingPermissionDevice;
                    }
                    shouldOpen = sOpenOnPermission;
                    sPendingPermissionDevice = null;
                    sOpenOnPermission = false;
                }
                if (granted && target != null && shouldOpen) {
                    openDeviceInternal(target);
                } else if (!granted) {
                    safeNotifyState(false, "USB PERMISSION DENIED");
                }
            } else if (UsbManager.ACTION_USB_DEVICE_ATTACHED.equals(action)) {
                if (device != null && isCandidateCdcDevice(device)) {
                    safeNotifyState(isConnected(),
                            "USB ATTACHED (" + formatVidPid(device) + ")");
                }
            } else if (UsbManager.ACTION_USB_DEVICE_DETACHED.equals(action)) {
                boolean wasActive = false;
                synchronized (STATE_LOCK) {
                    if (sPendingPermissionDevice != null && device != null
                            && sPendingPermissionDevice.getDeviceId() == device.getDeviceId()) {
                        sPendingPermissionDevice = null;
                        sOpenOnPermission = false;
                    }
                    if (sActiveDevice != null && device != null
                            && sActiveDevice.getDeviceId() == device.getDeviceId()) {
                        wasActive = true;
                    }
                }
                if (wasActive) {
                    closeInternal("USB DETACHED");
                }
            }
        }
    };

    public static void init(Context context) {
        if (context == null) {
            return;
        }
        synchronized (STATE_LOCK) {
            if (sAppContext == null) {
                sAppContext = context.getApplicationContext();
            }
            if (!sReceiverRegistered && sAppContext != null) {
                IntentFilter filter = new IntentFilter();
                filter.addAction(ACTION_USB_PERMISSION);
                filter.addAction(UsbManager.ACTION_USB_DEVICE_ATTACHED);
                filter.addAction(UsbManager.ACTION_USB_DEVICE_DETACHED);
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                    sAppContext.registerReceiver(USB_RECEIVER, filter, Context.RECEIVER_EXPORTED);
                } else {
                    sAppContext.registerReceiver(USB_RECEIVER, filter);
                }
                sReceiverRegistered = true;
            }
        }
    }

    public static String[] scanDevices(Context context) {
        init(context);
        UsbManager usbManager = getUsbManager(context);
        if (usbManager == null) {
            return new String[0];
        }
        List<UsbDevice> candidates = collectSortedCandidates(usbManager);
        String[] out = new String[candidates.size()];
        for (int i = 0; i < candidates.size(); ++i) {
            UsbDevice d = candidates.get(i);
            String product = d.getProductName();
            if (product == null || product.trim().isEmpty()) {
                product = "USB CDC (" + formatVidPid(d) + ")";
            }
            String mfg = d.getManufacturerName();
            String desc = (mfg != null && !mfg.trim().isEmpty())
                    ? (mfg.trim() + " " + product.trim())
                    : product.trim();
            boolean isStm = isStmDevice(d);
            out[i] = sanitizeField(d.getDeviceName()) + "\t"
                    + sanitizeField(desc) + "\t"
                    + formatVidPid(d) + "\t"
                    + (isStm ? "1" : "0");
        }
        return out;
    }

    public static boolean open(Context context, String preferredDeviceName) {
        init(context);
        UsbManager usbManager = getUsbManager(context);
        if (usbManager == null) {
            safeNotifyState(false, "USB HOST SERVICE UNAVAILABLE");
            return false;
        }

        UsbDevice selected = findTargetDevice(usbManager, preferredDeviceName);
        if (selected == null) {
            safeNotifyState(false, "NO USB CDC DEVICE DETECTED");
            return false;
        }

        synchronized (STATE_LOCK) {
            if (sRunning && sConnection != null && sActiveDevice != null
                    && sActiveDevice.getDeviceId() == selected.getDeviceId()) {
                return true;
            }
        }

        if (!usbManager.hasPermission(selected)) {
            Context appCtx;
            synchronized (STATE_LOCK) {
                sPendingPermissionDevice = selected;
                sOpenOnPermission = true;
                appCtx = sAppContext;
            }
            if (appCtx == null) {
                safeNotifyState(false, "NO ANDROID CONTEXT FOR USB PERMISSION");
                return false;
            }
            Intent permIntent = new Intent(ACTION_USB_PERMISSION);
            permIntent.setPackage(appCtx.getPackageName());
            int flags = PendingIntent.FLAG_UPDATE_CURRENT;
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                flags |= PendingIntent.FLAG_MUTABLE;
            }
            PendingIntent pi = PendingIntent.getBroadcast(appCtx, 0, permIntent, flags);
            safeNotifyState(false, "REQUESTING USB PERMISSION...");
            usbManager.requestPermission(selected, pi);
            return false;
        }

        return openDeviceInternal(selected);
    }

    public static int writeBytes(byte[] data) {
        if (data == null || data.length == 0) {
            return 0;
        }
        synchronized (WRITE_LOCK) {
            final UsbDeviceConnection conn;
            final UsbEndpoint outEp;
            synchronized (STATE_LOCK) {
                if (!sRunning || sConnection == null || sOutEndpoint == null) {
                    return -1;
                }
                conn = sConnection;
                outEp = sOutEndpoint;
            }

            int offset = 0;
            final int maxPacket = Math.max(outEp.getMaxPacketSize(), 64);
            while (offset < data.length) {
                int chunkLen = Math.min(data.length - offset, maxPacket);
                byte[] slice = (offset == 0 && chunkLen == data.length)
                        ? data
                        : Arrays.copyOfRange(data, offset, offset + chunkLen);
                int sent = conn.bulkTransfer(outEp, slice, slice.length, WRITE_TIMEOUT_MS);
                if (sent < 0) {
                    return -1;
                }
                if (sent == 0) {
                    break;
                }
                offset += sent;
            }
            return offset;
        }
    }

    public static void close() {
        closeInternal("DISCONNECTED");
    }

    public static boolean isConnected() {
        synchronized (STATE_LOCK) {
            return sRunning && sConnection != null && sInEndpoint != null;
        }
    }

    private static boolean openDeviceInternal(UsbDevice device) {
        closeInternal(null);

        UsbManager usbManager;
        synchronized (STATE_LOCK) {
            usbManager = getUsbManager(sAppContext);
        }
        if (usbManager == null || device == null) {
            safeNotifyState(false, "USB MANAGER UNAVAILABLE");
            return false;
        }

        CdcEndpoints cdc = findCdcInterfaces(device);
        if (cdc.dataInterface == null || cdc.inEndpoint == null || cdc.outEndpoint == null) {
            safeNotifyState(false, "NO CDC-ACM ENDPOINTS ON " + formatVidPid(device));
            return false;
        }

        UsbDeviceConnection conn = usbManager.openDevice(device);
        if (conn == null) {
            safeNotifyState(false, "FAILED TO OPEN USB DEVICE (" + formatVidPid(device) + ")");
            return false;
        }

        if (cdc.controlInterface != null && cdc.controlInterface != cdc.dataInterface) {
            if (!conn.claimInterface(cdc.controlInterface, true)) {
                conn.close();
                safeNotifyState(false, "FAILED TO CLAIM CDC CONTROL INTERFACE");
                return false;
            }
        }
        if (!conn.claimInterface(cdc.dataInterface, true)) {
            if (cdc.controlInterface != null && cdc.controlInterface != cdc.dataInterface) {
                conn.releaseInterface(cdc.controlInterface);
            }
            conn.close();
            safeNotifyState(false, "FAILED TO CLAIM CDC DATA INTERFACE");
            return false;
        }

        final int ctrlIfId = (cdc.controlInterface != null) ? cdc.controlInterface.getId() : 0;
        configureCdcLineCoding(conn, ctrlIfId, DEFAULT_BAUD_RATE);
        setControlLineState(conn, ctrlIfId, true, false);

        Thread reader = new Thread(() -> readerLoop(conn, cdc.inEndpoint), "MagSenseUsbReader");
        reader.setDaemon(true);

        synchronized (STATE_LOCK) {
            sActiveDevice = device;
            sConnection = conn;
            sControlInterface = cdc.controlInterface;
            sDataInterface = cdc.dataInterface;
            sInEndpoint = cdc.inEndpoint;
            sOutEndpoint = cdc.outEndpoint;
            sRunning = true;
            sReaderThread = reader;
        }

        reader.start();
        safeNotifyState(true, "USB CONNECTED (" + device.getDeviceName() + " " + formatVidPid(device) + ")");
        return true;
    }

    private static void closeInternal(String notifyReason) {
        Thread threadToJoin;
        UsbDeviceConnection connToClose;
        UsbInterface ctrlIf;
        UsbInterface dataIf;
        boolean hadSession;

        synchronized (STATE_LOCK) {
            hadSession = sRunning || sConnection != null || sActiveDevice != null;
            sRunning = false;
            threadToJoin = sReaderThread;
            sReaderThread = null;
            connToClose = sConnection;
            sConnection = null;
            ctrlIf = sControlInterface;
            sControlInterface = null;
            dataIf = sDataInterface;
            sDataInterface = null;
            sInEndpoint = null;
            sOutEndpoint = null;
            sActiveDevice = null;
        }

        if (threadToJoin != null && threadToJoin != Thread.currentThread()) {
            threadToJoin.interrupt();
            try {
                threadToJoin.join(300);
            } catch (InterruptedException ignored) {
                Thread.currentThread().interrupt();
            }
        }

        if (connToClose != null) {
            synchronized (WRITE_LOCK) {
                try {
                    if (ctrlIf != null) {
                        setControlLineState(connToClose, ctrlIf.getId(), false, false);
                        if (ctrlIf != dataIf) {
                            connToClose.releaseInterface(ctrlIf);
                        }
                    }
                    if (dataIf != null) {
                        connToClose.releaseInterface(dataIf);
                    }
                } catch (Exception ignored) {
                } finally {
                    connToClose.close();
                }
            }
        }

        if (notifyReason != null && hadSession) {
            safeNotifyState(false, notifyReason);
        }
    }

    private static void readerLoop(UsbDeviceConnection conn, UsbEndpoint inEp) {
        final int bufSize = Math.max(inEp.getMaxPacketSize() * 16, 4096);
        final byte[] rxBuf = new byte[bufSize];
        while (sRunning && !Thread.currentThread().isInterrupted()) {
            int n;
            try {
                n = conn.bulkTransfer(inEp, rxBuf, rxBuf.length, READ_TIMEOUT_MS);
            } catch (Exception ex) {
                break;
            }
            if (!sRunning) {
                break;
            }
            if (n > 0) {
                byte[] chunk = Arrays.copyOf(rxBuf, n);
                safeNotifyData(chunk);
            }
        }
    }

    private static void configureCdcLineCoding(UsbDeviceConnection conn, int ifaceIndex, int baudRate) {
        byte[] lineCoding = new byte[] {
                (byte) (baudRate & 0xFF),
                (byte) ((baudRate >> 8) & 0xFF),
                (byte) ((baudRate >> 16) & 0xFF),
                (byte) ((baudRate >> 24) & 0xFF),
                0x00, // 1 stop bit
                0x00, // No parity
                0x08  // 8 data bits
        };
        conn.controlTransfer(
                USB_RT_CDC_HOST_TO_IFACE,
                CDC_SET_LINE_CODING,
                0,
                ifaceIndex,
                lineCoding,
                lineCoding.length,
                CONTROL_TIMEOUT_MS);
    }

    private static void setControlLineState(UsbDeviceConnection conn, int ifaceIndex, boolean dtr, boolean rts) {
        int value = (dtr ? 0x01 : 0x00) | (rts ? 0x02 : 0x00);
        conn.controlTransfer(
                USB_RT_CDC_HOST_TO_IFACE,
                CDC_SET_CONTROL_LINE_STATE,
                value,
                ifaceIndex,
                null,
                0,
                CONTROL_TIMEOUT_MS);
    }

    private static final class CdcEndpoints {
        UsbInterface controlInterface;
        UsbInterface dataInterface;
        UsbEndpoint inEndpoint;
        UsbEndpoint outEndpoint;
    }

    private static CdcEndpoints findCdcInterfaces(UsbDevice device) {
        CdcEndpoints result = new CdcEndpoints();
        final int ifaceCount = device.getInterfaceCount();

        for (int i = 0; i < ifaceCount; ++i) {
            UsbInterface iface = device.getInterface(i);
            if (iface.getInterfaceClass() == UsbConstants.USB_CLASS_COMM && result.controlInterface == null) {
                result.controlInterface = iface;
            } else if (iface.getInterfaceClass() == UsbConstants.USB_CLASS_CDC_DATA && result.dataInterface == null) {
                UsbEndpoint inEp = null;
                UsbEndpoint outEp = null;
                for (int e = 0; e < iface.getEndpointCount(); ++e) {
                    UsbEndpoint ep = iface.getEndpoint(e);
                    if (ep.getType() == UsbConstants.USB_ENDPOINT_XFER_BULK) {
                        if (ep.getDirection() == UsbConstants.USB_DIR_IN && inEp == null) {
                            inEp = ep;
                        } else if (ep.getDirection() == UsbConstants.USB_DIR_OUT && outEp == null) {
                            outEp = ep;
                        }
                    }
                }
                if (inEp != null && outEp != null) {
                    result.dataInterface = iface;
                    result.inEndpoint = inEp;
                    result.outEndpoint = outEp;
                }
            }
        }

        // Fallback: any interface containing both Bulk IN and Bulk OUT
        if (result.dataInterface == null) {
            for (int i = 0; i < ifaceCount; ++i) {
                UsbInterface iface = device.getInterface(i);
                UsbEndpoint inEp = null;
                UsbEndpoint outEp = null;
                for (int e = 0; e < iface.getEndpointCount(); ++e) {
                    UsbEndpoint ep = iface.getEndpoint(e);
                    if (ep.getType() == UsbConstants.USB_ENDPOINT_XFER_BULK) {
                        if (ep.getDirection() == UsbConstants.USB_DIR_IN && inEp == null) {
                            inEp = ep;
                        } else if (ep.getDirection() == UsbConstants.USB_DIR_OUT && outEp == null) {
                            outEp = ep;
                        }
                    }
                }
                if (inEp != null && outEp != null) {
                    result.dataInterface = iface;
                    result.inEndpoint = inEp;
                    result.outEndpoint = outEp;
                    if (result.controlInterface == null && ifaceCount > 0) {
                        result.controlInterface = device.getInterface(0);
                    }
                    break;
                }
            }
        }
        return result;
    }

    private static boolean isStmVcpExact(UsbDevice d) {
        return d.getVendorId() == STM_VID && d.getProductId() == STM_VCP_PID;
    }

    private static boolean isStmDevice(UsbDevice d) {
        if (d.getVendorId() == STM_VID) {
            return true;
        }
        String mfg = d.getManufacturerName();
        String prod = d.getProductName();
        return (mfg != null && mfg.toLowerCase(Locale.ROOT).contains("magsense"))
                || (prod != null && prod.toLowerCase(Locale.ROOT).contains("stm"));
    }

    private static boolean isCandidateCdcDevice(UsbDevice d) {
        if (isStmDevice(d)) {
            return true;
        }
        CdcEndpoints cdc = findCdcInterfaces(d);
        return cdc.dataInterface != null && cdc.inEndpoint != null && cdc.outEndpoint != null;
    }

    private static List<UsbDevice> collectSortedCandidates(UsbManager usbManager) {
        Map<String, UsbDevice> map = usbManager.getDeviceList();
        List<UsbDevice> list = new ArrayList<>();
        if (map == null || map.isEmpty()) {
            return list;
        }
        for (UsbDevice d : map.values()) {
            if (isCandidateCdcDevice(d)) {
                list.add(d);
            }
        }
        Collections.sort(list, new Comparator<UsbDevice>() {
            @Override
            public int compare(UsbDevice a, UsbDevice b) {
                int pa = isStmVcpExact(a) ? 0 : (isStmDevice(a) ? 1 : 2);
                int pb = isStmVcpExact(b) ? 0 : (isStmDevice(b) ? 1 : 2);
                if (pa != pb) {
                    return Integer.compare(pa, pb);
                }
                return a.getDeviceName().compareTo(b.getDeviceName());
            }
        });
        return list;
    }

    private static UsbDevice findTargetDevice(UsbManager usbManager, String preferredDeviceName) {
        List<UsbDevice> candidates = collectSortedCandidates(usbManager);
        if (candidates.isEmpty()) {
            return null;
        }
        if (preferredDeviceName != null && !preferredDeviceName.trim().isEmpty()) {
            String wanted = preferredDeviceName.trim();
            for (UsbDevice d : candidates) {
                if (wanted.equals(d.getDeviceName())) {
                    return d;
                }
            }
        }
        return candidates.get(0);
    }

    private static UsbManager getUsbManager(Context context) {
        Context ctx = context != null ? context : sAppContext;
        if (ctx == null) {
            return null;
        }
        return (UsbManager) ctx.getSystemService(Context.USB_SERVICE);
    }

    private static UsbDevice extractUsbDevice(Intent intent) {
        if (intent == null) {
            return null;
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            return intent.getParcelableExtra(UsbManager.EXTRA_DEVICE, UsbDevice.class);
        }
        @SuppressWarnings("deprecation")
        UsbDevice dev = intent.getParcelableExtra(UsbManager.EXTRA_DEVICE);
        return dev;
    }

    private static String formatVidPid(UsbDevice d) {
        return String.format(Locale.ROOT, "%04X:%04X", d.getVendorId() & 0xFFFF, d.getProductId() & 0xFFFF);
    }

    private static String sanitizeField(String s) {
        if (s == null) {
            return "";
        }
        return s.replace('\t', ' ').replace('\n', ' ').replace('\r', ' ');
    }

    private static void safeNotifyData(byte[] data) {
        try {
            nativeOnUsbData(data);
        } catch (UnsatisfiedLinkError ignored) {
        }
    }

    private static void safeNotifyState(boolean connected, String statusText) {
        try {
            nativeOnUsbState(connected, statusText != null ? statusText : "");
        } catch (UnsatisfiedLinkError ignored) {
        }
    }
}
