package com.teamhippodrome.stadion;

import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;

import org.libsdl.app.SDLActivity;

// The game is libmain.so (the repository's CMakeLists.txt); SDL itself is libSDL3.so.
public class StadionActivity extends SDLActivity {
    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        // SDL requests FULL_USER for a resizable window without an orientation hint.
        // Keep the manifest's sensorLandscape so the launcher and game can rotate to either landscape side.
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL3", "main" };
    }

    // main.cpp defines a plain main() (it does not include SDL_main.h, which would rename it to SDL_main)
    @Override
    protected String getMainFunction() {
        return "main";
    }

    // The file name of a content:// link from the file picker, or null. Called from launcher.cpp (ImportPicked): links
    // such as the Downloads folder's end in a number (".../document/msf:1000025301"), not the file's name.
    public String displayName(String uri) {
        try (Cursor c = getContentResolver().query(Uri.parse(uri), new String[] { OpenableColumns.DISPLAY_NAME },
                                                   null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0)) {
                return c.getString(0);
            }
        } catch (Exception e) {
            // fall back to the link's last part
        }
        return null;
    }

    // Keeps the access to a picked file after the app is closed, for reading and writing. 1 when Android allows it.
    // Called from linked_save.cpp, as openPicked is.
    public int keepAccess(String uri) {
        try {
            getContentResolver().takePersistableUriPermission(
                Uri.parse(uri), Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
            return 1;
        } catch (Exception e) { // the app that offers the file does not allow it
            return 0;
        }
    }

    // A file descriptor of a picked file, which the caller closes, or -1. mode: "r", or "rw" to write over it.
    public int openPicked(String uri, String mode) {
        try (ParcelFileDescriptor file = getContentResolver().openFileDescriptor(Uri.parse(uri), mode)) {
            return file != null ? file.detachFd() : -1;
        } catch (Exception e) { // deleted, moved, or the access was taken back
            return -1;
        }
    }
}
