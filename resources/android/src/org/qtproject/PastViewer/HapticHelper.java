package org.qtproject.PastViewer;

import android.app.Activity;
import android.view.HapticFeedbackConstants;
import android.view.View;

public final class HapticHelper {
    private HapticHelper() {}

    public static void selection(Activity activity, boolean major) {
        if (activity == null)
            return;

        activity.runOnUiThread(() -> {
            View view = activity.getWindow().getDecorView();
            view.performHapticFeedback(major
                    ? HapticFeedbackConstants.KEYBOARD_TAP
                    : HapticFeedbackConstants.CLOCK_TICK);
        });
    }
}
