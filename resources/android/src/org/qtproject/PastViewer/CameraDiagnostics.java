package org.qtproject.PastViewer;

import android.content.Context;
import android.graphics.ImageFormat;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraManager;
import android.os.Build;
import java.util.Arrays;

public final class CameraDiagnostics {
    private CameraDiagnostics() {}

    public static String describe(Context context, String selectedId) {
        StringBuilder report = new StringBuilder("Android: ")
                .append(Build.VERSION.RELEASE).append(" | API: ").append(Build.VERSION.SDK_INT)
                .append("\nDevice: ").append(Build.MANUFACTURER).append(" ").append(Build.MODEL);
        try {
            CameraManager manager = (CameraManager) context.getSystemService(Context.CAMERA_SERVICE);
            if (manager == null)
                return report.append("\nCamera service unavailable").toString();
            String[] ids = manager.getCameraIdList();
            report.append("\nCamera2 IDs: ").append(Arrays.toString(ids));
            report.append("\nQt selected ID: ").append(selectedId);
            for (String id : ids) {
                try {
                    appendCamera(report, manager, id);
                } catch (Exception e) {
                    report.append("\nID ").append(id).append(": ").append(e.toString());
                }
            }
        } catch (Exception e) {
            report.append("\nCamera2 query failed: ").append(e.toString());
        }
        return report.toString();
    }

    private static void appendCamera(StringBuilder report, CameraManager manager, String id)
            throws android.hardware.camera2.CameraAccessException {
        CameraCharacteristics c = manager.getCameraCharacteristics(id);
        report.append("\nCamera2 ID: ").append(id);
        report.append(" | Facing: ").append(c.get(CameraCharacteristics.LENS_FACING));
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R)
            report.append("\nZoom ratio range: ")
                    .append(c.get(CameraCharacteristics.CONTROL_ZOOM_RATIO_RANGE));
        else
            report.append("\nZoom ratio range: unavailable before API 30");
        report.append("\nMax digital zoom: ")
                .append(c.get(CameraCharacteristics.SCALER_AVAILABLE_MAX_DIGITAL_ZOOM));
        report.append("\nSensor pixel array: ")
                .append(c.get(CameraCharacteristics.SENSOR_INFO_PIXEL_ARRAY_SIZE));
        report.append("\nSensor active array: ")
                .append(c.get(CameraCharacteristics.SENSOR_INFO_ACTIVE_ARRAY_SIZE));
        report.append("\nSensor physical size (mm): ")
                .append(c.get(CameraCharacteristics.SENSOR_INFO_PHYSICAL_SIZE));
        int[] capabilities = c.get(CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES);
        boolean rawSupported = false;
        if (capabilities != null) {
            for (int capability : capabilities)
                rawSupported |= capability == CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES_RAW;
        }
        report.append("\nRAW capability: ").append(rawSupported ? "supported" : "not reported");
        StreamConfigurationMap streams = c.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
        if (streams != null) {
            report.append("\nRAW sensor output sizes: ")
                    .append(Arrays.toString(streams.getOutputSizes(ImageFormat.RAW_SENSOR)));
            report.append("\nJPEG output sizes: ")
                    .append(Arrays.toString(streams.getOutputSizes(ImageFormat.JPEG)));
            report.append("\nYUV output sizes: ")
                    .append(Arrays.toString(streams.getOutputSizes(ImageFormat.YUV_420_888)));
        }
        report.append("\nFocal lengths (mm): ")
                .append(Arrays.toString(c.get(CameraCharacteristics.LENS_INFO_AVAILABLE_FOCAL_LENGTHS)));
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P)
            report.append("\nPhysical camera IDs: ").append(c.getPhysicalCameraIds());
    }
}
