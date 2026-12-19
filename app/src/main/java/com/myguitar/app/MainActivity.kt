package com.myguitar.app

import android.content.Context
import android.content.res.AssetManager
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
import java.io.File

// Play screen, first slice. The full fretboard (frets 0-22, ~7 visible,
// frozen fret 0, bottom strip) lives in the web shell today and is ported
// here in Step 0 — this slice keeps a minimal 6-string tap strip so the
// sound path can be tested on the phone without rebuilding the fretboard.
// Do not present this strip as the finished fretboard.
class MainActivity : ComponentActivity() {
    private val engine = AudioEngine()
    private var electric by mutableStateOf(false)
    private var cabBypassed by mutableStateOf(false)
    private var status by mutableStateOf("Starting…")
    private var xruns by mutableStateOf(0)
    private var latencyMs by mutableStateOf(0)

    // Standard tuning, open strings E2 A2 D3 G3 B3 E4.
    private val openStrings = doubleArrayOf(82.41, 110.0, 146.83, 196.0, 246.94, 329.63)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val prefs = getSharedPreferences("my-guitar", Context.MODE_PRIVATE)
        electric = prefs.getBoolean("electric", false)

        // Lilv cannot scan compressed APK assets in place — copy
        // assets/plugins/ to filesDir/plugins before loading.
        val pluginsDir = File(filesDir, "plugins")
        val apkUpdateTime = try {
            packageManager.getPackageInfo(packageName, 0).lastUpdateTime
        } catch (_: Exception) {
            0L
        }
        copyAssetsRecursive(assets, "plugins", pluginsDir, apkUpdateTime)

        engine.loadPlugins(pluginsDir.absolutePath)
        engine.setElectric(electric)
        val started = engine.start()
        latencyMs = engine.latencyMs()
        xruns = engine.nativeXrunCount()
        status = if (started) engine.nativeStatusText()
                 else "Sound engine did not start. " + engine.nativeStatusText()
        setContent {
            Column(Modifier.fillMaxSize().padding(16.dp)) {
                Text("my-guitar — sound slice 2")
                // Honest label: nativeStatusText() reports which real LV2
                // plugins loaded or which are missing (passing dry audio).
                Text(if (electric) "Electric (LV2: GxBlueAmp + GxUltraCab)" else "Acoustic (dry)")
                Text(status)
                Text("XRuns: $xruns (measured) — Latency: ${if (latencyMs > 0) "$latencyMs ms (measured)" else "not measured yet"}")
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
                Row {
                    Button(onClick = {
                        cabBypassed = !cabBypassed
                        engine.setCabBypassed(cabBypassed)
                        status = engine.nativeStatusText()
                    }) {
                        Text(if (cabBypassed) "Cab: OFF — tap to turn on" else "Cab: ON — tap to bypass")
                    }
                }
                // Six strings, tap to pluck. Re-pluck replaces the note.
                openStrings.forEachIndexed { i, freq ->
                    Button(onClick = {
                        engine.pluck(i, freq)
                        xruns = engine.nativeXrunCount()
                        latencyMs = engine.latencyMs()
                    }) {
                        Text("String ${i + 1} — ${"%.2f".format(freq)} Hz")
                    }
                }
                Text("Chain: dry (-12 dB) → GxBlueAmp (-6 dB) → GxUltraCab (-6 dB) → limiter (-1 dBFS) → Oboe")
                Text("Missing LV2 plugins pass dry audio and are reported above.")
            }
        }
    }

    private fun copyAssetsRecursive(
        assets: AssetManager,
        assetPath: String,
        targetDir: File,
        apkUpdateTime: Long,
    ) {
        val entries = assets.list(assetPath) ?: return
        if (entries.isEmpty()) return
        if (!targetDir.exists()) targetDir.mkdirs()
        for (entry in entries) {
            if (entry == "README.md") continue
            val childAsset = "$assetPath/$entry"
            val childTarget = File(targetDir, entry)
            val subEntries = assets.list(childAsset)
            if (!subEntries.isNullOrEmpty()) {
                copyAssetsRecursive(assets, childAsset, childTarget, apkUpdateTime)
            } else {
                val needsCopy = !childTarget.exists() ||
                    childTarget.lastModified() < apkUpdateTime
                if (needsCopy) {
                    assets.open(childAsset).use { input ->
                        childTarget.outputStream().use { output ->
                            input.copyTo(output)
                        }
                    }
                    // Ensure .so binaries remain readable/executable if needed.
                    if (entry.endsWith(".so")) {
                        childTarget.setReadable(true, true)
                    }
                }
            }
        }
    }

    override fun onDestroy() {
        engine.stop()
        super.onDestroy()
    }
}
