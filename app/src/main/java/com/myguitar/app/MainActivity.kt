package com.myguitar.app

import android.content.Context
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Button
import androidx.compose.material3.Text
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp

// Play screen, first slice. The full fretboard (frets 0-22, ~7 visible,
// frozen fret 0, bottom strip) lives in the web shell today and is ported
// here in Step 0 — this slice keeps a minimal 6-string tap strip so the
// sound path can be tested on the phone without rebuilding the fretboard.
// Do not present this strip as the finished fretboard.
class MainActivity : ComponentActivity() {
    private val engine = AudioEngine()
    private var electric by mutableStateOf(false)
    private var status by mutableStateOf("Starting…")
    private var xruns by mutableStateOf(0)

    // Standard tuning, open strings E2 A2 D3 G3 B3 E4.
    private val openStrings = doubleArrayOf(82.41, 110.0, 146.83, 196.0, 246.94, 329.63)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val prefs = getSharedPreferences("my-guitar", Context.MODE_PRIVATE)
        electric = prefs.getBoolean("electric", false)
        engine.setElectric(electric)
        val started = engine.start()
        status = if (started) engine.nativeStatusText()
                 else "Sound engine not built for Android yet — see README.md. " +
                      engine.nativeStatusText()
        setContent {
            Column(Modifier.fillMaxSize().padding(16.dp)) {
                Text("my-guitar — sound slice 1")
                Text(if (electric) "Electric (GxBlueAmp + GxUltraCab)" else "Acoustic (dry)")
                Text(status)
                Text("XRuns: $xruns (measured, 0 = none so far)")
                Row {
                    Button(onClick = {
                        electric = !electric
                        engine.setElectric(electric)
                        prefs.edit().putBoolean("electric", electric).apply()
                        status = engine.nativeStatusText()
                    }) {
                        Text(if (electric) "Switch to Acoustic" else "Switch to Electric")
                    }
                }
                // Six strings, tap to pluck. Re-pluck replaces the note.
                openStrings.forEachIndexed { i, freq ->
                    Button(onClick = {
                        engine.pluck(i, freq)
                        xruns = engine.nativeXrunCount()
                    }) {
                        Text("String ${i + 1} — ${"%.2f".format(freq)} Hz")
                    }
                }
                Text("Chain: dry → GxBlueAmp → GxUltraCab → limiter → Oboe")
                Text("Plugins load only when bundled for arm64 (see README).")
            }
        }
    }

    override fun onDestroy() {
        engine.stop()
        super.onDestroy()
    }
}
