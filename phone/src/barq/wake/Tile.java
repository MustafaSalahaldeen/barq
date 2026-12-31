package barq.wake;

import android.service.quicksettings.TileService;
import android.widget.Toast;

/** The same from the quick settings, without opening anything. */
public class Tile extends TileService {
    @Override public void onStartListening() {
        android.service.quicksettings.Tile t = getQsTile();
        if (t != null) { t.setState(android.service.quicksettings.Tile.STATE_INACTIVE); t.updateTile(); }
    }
    @Override public void onClick() {
        new Thread(() -> {
            int r = Wake.send(this);
            getMainExecutor8(() -> Toast.makeText(this, r == Wake.SENT ? R.string.sent : r == Wake.NO_WIFI ? R.string.nowifi : R.string.failed, Toast.LENGTH_SHORT).show());
        }).start();
    }
    private void getMainExecutor8(Runnable r) { new android.os.Handler(android.os.Looper.getMainLooper()).post(r); }
}
