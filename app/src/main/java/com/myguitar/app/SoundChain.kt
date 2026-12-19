package com.myguitar.app

// Chain / plugin / preset data model (plan §3). A preset is a chain +
// parameters + model/IR file, stored as JSON on the phone.
// First slice: two built-in presets, both pointing at the Step 2 chain
// (GxBlueAmp + GxUltraCab). They do NOT sound until the LV2 plugins
// are bundled — a preset naming a missing plugin falls back to dry
// and shows "missing: X", never crashes, never goes silent.
data class PluginSlot(
    val role: String, // drive | amp | cab | utility
    val pluginUri: String,
    val pluginName: String,
    val bypassed: Boolean = false,
    val params: Map<String, Float> = emptyMap(),
)

data class Preset(
    val id: String,
    val name: String,
    val chain: List<PluginSlot>,
    val modelFile: String? = null, // .nam / RTNeural JSON, Step 4/5
    val irFile: String? = null, // IR .wav for GxUltraCab
    val volume: Float = 1f,
)

object BuiltInPresets {
    // Clean: GxBlueAmp (Fender Princeton/Champ clean) + GxUltraCab.
    val clean = Preset(
        id = "clean",
        name = "Clean",
        chain = listOf(
            PluginSlot("amp", "http://guitarix.sourceforge.net/plugins/gx_BlueAmp#BlueAmp", "GxBlueAmp"),
            PluginSlot("cab", "http://guitarix.sourceforge.net/plugins/gx_UltraCab#UltraCab", "GxUltraCab"),
        ),
        irFile = "irs/clean-1x12.wav",
    )
    // Crunch: GxSD1 drive in front of GxPlexi, then cab. Step 3.
    val crunch = Preset(
        id = "crunch",
        name = "Crunch",
        chain = listOf(
            PluginSlot("drive", "http://guitarix.sourceforge.net/plugins/gx_SD1#SD1", "GxSD1"),
            PluginSlot("amp", "http://guitarix.sourceforge.net/plugins/gx_Plexi#Plexi", "GxPlexi"),
            PluginSlot("cab", "http://guitarix.sourceforge.net/plugins/gx_UltraCab#UltraCab", "GxUltraCab"),
        ),
        irFile = "irs/crunch-4x12.wav",
    )
    val all = listOf(clean, crunch)
}
