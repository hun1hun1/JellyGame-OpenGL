package com.jellygame.stage7;

import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.os.Build;
import android.os.Bundle;
import android.window.OnBackInvokedDispatcher;
import org.libsdl.app.SDLActivity;

public final class JellyGameActivity extends SDLActivity {
    private AudioManager audioManager;
    private AudioFocusRequest audioRequest;
    private boolean foreground;

    private static native void updateAudioFocus(boolean hasFocus);
    private static native void enqueueBack();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                OnBackInvokedDispatcher.PRIORITY_DEFAULT, JellyGameActivity::enqueueBack);
        }
    }

    @Override
    public void onBackPressed() {
        enqueueBack();
    }

    @Override
    protected void onResume() {
        super.onResume();
        foreground = true;
        if (audioManager == null) {
            audioManager = getSystemService(AudioManager.class);
        }
        if (audioManager == null) {
            updateAudioFocus(true);
            return;
        }
        if (audioRequest == null) {
            AudioAttributes attributes = new AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_GAME)
                .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                .build();
            audioRequest = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                .setAudioAttributes(attributes)
                .setAcceptsDelayedFocusGain(true)
                .setWillPauseWhenDucked(true)
                .setOnAudioFocusChangeListener(change -> updateAudioFocus(foreground && change == AudioManager.AUDIOFOCUS_GAIN))
                .build();
        }
        updateAudioFocus(audioManager.requestAudioFocus(audioRequest) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED);
    }

    @Override
    protected void onPause() {
        foreground = false;
        if (audioRequest != null) {
            audioManager.abandonAudioFocusRequest(audioRequest);
        }
        updateAudioFocus(false);
        super.onPause();
    }
}
