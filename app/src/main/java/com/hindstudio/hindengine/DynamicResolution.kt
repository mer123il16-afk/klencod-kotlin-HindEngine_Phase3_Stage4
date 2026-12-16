package com.hindstudio.hindengine

import kotlin.math.max
import kotlin.math.min
import kotlin.math.round

/**
 * Dynamic resolution controller. Feed it the measured FPS every stats tick (~0.5 s); it lowers the render scale
 * quickly when the device can't hold [targetFps] and raises it slowly once there is headroom (hysteresis, no flapping).
 * Pure Kotlin: no Android classes.
 */
class DynamicResolution(var targetFps: Int, val minScale: Float, val maxScale: Float) {
    var scale = maxScale
        private set
    private var slow = 0
    private var fast = 0

    /** Returns the new scale when it changed, otherwise null. */
    fun update(fps: Int): Float? {
        if (fps <= 0 || targetFps <= 0) return null
        val before = scale
        when {
            fps < targetFps * 0.88f -> { slow++; fast = 0; if (slow >= 2) { scale = quant(max(minScale, scale - 0.1f)); slow = 0 } }
            fps >= targetFps * 0.97f -> { fast++; slow = 0; if (fast >= 6) { scale = quant(min(maxScale, scale + 0.05f)); fast = 0 } }
            else -> { slow = 0; fast = 0 }
        }
        return if (scale != before) scale else null
    }

    fun reset() { scale = maxScale; slow = 0; fast = 0 }

    private fun quant(v: Float) = round(v * 20f) / 20f
}
