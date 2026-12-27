package io.github.codalilitari.openbattleblitz;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInstaller;
import android.widget.Toast;

public final class InstallReceiver extends BroadcastReceiver {
    @Override public void onReceive(Context context,Intent result) {
        int code=result.getIntExtra(PackageInstaller.EXTRA_STATUS,PackageInstaller.STATUS_FAILURE);
        if (code==PackageInstaller.STATUS_SUCCESS) return;
        if (code==PackageInstaller.STATUS_PENDING_USER_ACTION) {
            Intent confirm=result.getParcelableExtra(Intent.EXTRA_INTENT);
            if (confirm!=null) {
                try {
                    context.startActivity(confirm.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
                    return;
                } catch (RuntimeException ignored) {}
            }
        }
        Toast.makeText(context,"Update not installed. The current player is still available.",Toast.LENGTH_LONG).show();
    }
}
