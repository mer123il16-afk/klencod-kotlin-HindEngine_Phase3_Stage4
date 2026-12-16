package com.hindstudio.hindengine

import android.app.ActivityManager
import android.content.Context
import android.os.Build
import android.view.WindowManager

/**
 * Detects what the phone can do and maps it to graphics settings, so the engine runs on weak, mid and strong devices
 * without crashing. The decision functions are pure (testable on a PC); only [detect] touches Android.
 */
object DeviceProfile {
    class Info(val ramMb: Int, val cores: Int, val refreshHz: Int, val renderer: String, val sdk: Int, val lowRam: Boolean)

    /** quality: 0 low, 1 medium, 2 high. shadowRes 0 = shadows off. */
    class Settings(val quality: Int, val renderScale: Float, val shadowRes: Int, val maxTex: Int, val bloom: Boolean, val fpsCap: Int)

    const val AUTO = 3

    private val WEAK_GPU = listOf("mali-4", "mali-t6", "mali-t7", "adreno (tm) 2", "adreno (tm) 3", "adreno (tm) 4", "powervr sgx", "vivante", "tegra 3", "llvmpipe-weak")
    private val MID_GPU = listOf("adreno (tm) 5", "mali-t8", "mali-g31", "mali-g51", "mali-g52", "powervr ge8", "powervr gm9")

    fun tier(i: Info): Int {
        val gpu = i.renderer.lowercase()
        if (i.lowRam || i.ramMb < 3000 || i.cores <= 4 || WEAK_GPU.any { gpu.contains(it) }) return 0
        if (i.ramMb < 6000 || i.cores < 8 || i.sdk < 28 || MID_GPU.any { gpu.contains(it) }) return 1
        return 2
    }

    /** FPS limits the screen can actually show (30/60/90/120 up to its refresh rate). */
    fun allowedFps(refreshHz: Int): List<Int> = listOf(30, 60, 90, 120).filter { it == 30 || it == 60 || it <= refreshHz + 2 }

    fun clampFps(wanted: Int, refreshHz: Int): Int {
        val ok = allowedFps(refreshHz)
        return ok.lastOrNull { it <= wanted } ?: ok.first()
    }

    /** Settings for a fixed quality level (0..2). */
    fun manual(q: Int, i: Info, wantedFps: Int): Settings = when (q.coerceIn(0, 2)) {
        0 -> Settings(0, 0.6f, 512, 512, false, clampFps(wantedFps, i.refreshHz))
        1 -> Settings(1, 0.8f, 1024, 1024, false, clampFps(wantedFps, i.refreshHz))
        else -> Settings(2, 1.0f, 2048, 2048, true, clampFps(wantedFps, i.refreshHz))
    }

    /** Settings chosen automatically for this phone. Weak phones get no shadows/bloom and a 30 FPS target. */
    fun auto(i: Info): Settings = when (tier(i)) {
        0 -> Settings(0, 0.6f, 0, 512, false, 30)
        1 -> Settings(1, 0.8f, 1024, 1024, false, clampFps(60, i.refreshHz))
        else -> Settings(2, 1.0f, 2048, 2048, true, clampFps(i.refreshHz, i.refreshHz))
    }

    fun describe(i: Info): String = "RAM ${i.ramMb} MB • ${i.cores} cores • ${i.refreshHz} Hz • ${i.renderer.ifBlank { "GPU ?" }}"

    @Suppress("DEPRECATION")
    fun detect(c: Context): Info {
        val am = c.getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager
        val mi = ActivityManager.MemoryInfo()
        am.getMemoryInfo(mi)
        val wm = c.getSystemService(Context.WINDOW_SERVICE) as WindowManager
        val hz = Math.round(wm.defaultDisplay.refreshRate).coerceAtLeast(30)
        val gl = Native.str(Native.getGlInfo())
        return Info((mi.totalMem / 1048576L).toInt(), Runtime.getRuntime().availableProcessors(), hz,
            gl.substringBefore(" | "), Build.VERSION.SDK_INT, am.isLowRamDevice)
    }
}
