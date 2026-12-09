package cn.crossdesk.mobile;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;

/** Only this entry point is public. Never forward external peer or credential extras. */
public final class WuDeskLauncher extends Activity {
    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        startActivity(new Intent(this, MainActivity.class)
                .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP));
        finish();
    }
}
