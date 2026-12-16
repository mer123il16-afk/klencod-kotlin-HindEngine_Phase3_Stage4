package com.hindstudio.hindengine

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.opengl.GLSurfaceView
import android.view.MotionEvent
import android.view.View
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10
import kotlin.math.abs
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min

class JoystickView(c: Context) : View(c) {
    private var active = false
    private var bx = 0f; private var by = 0f; private var kx = 0f; private var ky = 0f; private var r = 1f
    private val ring = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE; strokeWidth = 4f; color = 0xAAFF7A00.toInt() }
    private val knob = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.FILL; color = 0x88FF7A00.toInt() }
    fun show(x: Float, y: Float, radius: Float) { active = true; bx = x; by = y; kx = x; ky = y; r = radius; invalidate() }
    fun move(x: Float, y: Float) {
        var dx = x - bx; var dy = y - by
        val l = hypot(dx, dy)
        if (l > r) { dx = dx / l * r; dy = dy / l * r }
        kx = bx + dx; ky = by + dy; invalidate()
    }
    fun hide() { active = false; invalidate() }
    override fun onDraw(canvas: Canvas) {
        if (!active) return
        canvas.drawCircle(bx, by, r, ring)
        canvas.drawCircle(kx, ky, r * 0.4f, knob)
    }
}

/** 3D viewport. Handles touch: orbit / pinch-zoom+pan / select / transform drag, and the play-mode joystick. */
class EngineView(ctx: Context) : GLSurfaceView(ctx) {
    interface Listener {
        fun onSelectionChanged()
        fun onDragStart()
        fun onDragEnd()
    }

    var listener: Listener? = null
    var onStats: ((Int) -> Unit)? = null
    var overlay: JoystickView? = null
    @Volatile var fpsCap = 60
    @Volatile var refreshHz = 60f
    var playing = false
    var tool = 0
    private var scale = 1f

    private var mode = 0 // 0 none, 1 orbit, 2 transform, 3 pinch
    private var lastX = 0f; private var lastY = 0f; private var downX = 0f; private var downY = 0f
    private var downT = 0L; private var travel = 0f
    private var pinchDist = 1f; private var midX = 0f; private var midY = 0f

    private var stickId = -1; private var lookId = -1
    private var stickCx = 0f; private var stickCy = 0f; private var lookX = 0f; private var lookY = 0f

    private var lastNs = 0L; private var frames = 0; private var fpsAcc = 0f

    init {
        setEGLContextClientVersion(3)
        setEGLConfigChooser(8, 8, 8, 8, 24, 0)
        preserveEGLContextOnPause = true
        setRenderer(object : GLSurfaceView.Renderer {
            override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) { Native.surfaceCreated(); lastNs = System.nanoTime() }
            override fun onSurfaceChanged(gl: GL10?, w: Int, h: Int) { Native.surfaceChanged(w, h) }
            override fun onDrawFrame(gl: GL10?) {
                var now = System.nanoTime()
                if (fpsCap + 5 < refreshHz) {          // cap lower than the screen rate: sleep to the target frame time
                    val target = 1_000_000_000L / fpsCap
                    val el = now - lastNs
                    if (el < target) {
                        try { Thread.sleep((target - el) / 1_000_000L) } catch (_: InterruptedException) {}
                        now = System.nanoTime()
                    }
                }
                val dt = (now - lastNs) / 1e9f
                lastNs = now
                Native.draw(dt)
                frames++
                fpsAcc += dt
                if (fpsAcc >= 0.5f) {
                    val fps = (frames / fpsAcc).toInt()
                    frames = 0; fpsAcc = 0f
                    post { onStats?.invoke(fps) }
                }
            }
        })
        renderMode = RENDERMODE_CONTINUOUSLY
    }

    fun setRenderScale(s: Float) { scale = s; applyScale() }
    private fun applyScale() {
        if (width <= 0 || height <= 0) return
        if (scale >= 0.99f) holder.setSizeFromLayout()
        else holder.setFixedSize(max(64, (width * scale).toInt()), max(64, (height * scale).toInt()))
    }
    override fun onSizeChanged(w: Int, h: Int, ow: Int, oh: Int) { super.onSizeChanged(w, h, ow, oh); applyScale() }

    // surface-pixel conversion (surface may be rendered at a lower resolution than the view)
    private fun s(v: Float) = v * scale

    override fun onTouchEvent(e: MotionEvent): Boolean {
        if (playing) return playTouch(e)
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                lastX = e.x; lastY = e.y; downX = e.x; downY = e.y; downT = e.eventTime; travel = 0f
                if (tool != 0 && Native.beginDrag(s(e.x), s(e.y))) { mode = 2; listener?.onDragStart() } else mode = 1
            }
            MotionEvent.ACTION_POINTER_DOWN -> {
                if (mode == 2) { Native.endDrag(); listener?.onDragEnd() }
                mode = 3; travel = 999f
                if (e.pointerCount >= 2) {
                    pinchDist = max(1f, hypot(e.getX(0) - e.getX(1), e.getY(0) - e.getY(1)))
                    midX = (e.getX(0) + e.getX(1)) / 2; midY = (e.getY(0) + e.getY(1)) / 2
                }
            }
            MotionEvent.ACTION_MOVE -> when (mode) {
                1 -> {
                    val dx = e.x - lastX; val dy = e.y - lastY
                    travel += abs(dx) + abs(dy)
                    lastX = e.x; lastY = e.y
                    Native.orbit(s(dx), s(dy))
                }
                2 -> {
                    val dx = e.x - lastX; val dy = e.y - lastY
                    lastX = e.x; lastY = e.y
                    Native.drag(s(e.x), s(e.y), s(dx), s(dy))
                }
                3 -> if (e.pointerCount >= 2) {
                    val d = max(1f, hypot(e.getX(0) - e.getX(1), e.getY(0) - e.getY(1)))
                    val mx = (e.getX(0) + e.getX(1)) / 2; val my = (e.getY(0) + e.getY(1)) / 2
                    Native.zoom(d / pinchDist)
                    Native.pan(s(mx - midX), s(my - midY))
                    pinchDist = d; midX = mx; midY = my
                }
            }
            MotionEvent.ACTION_POINTER_UP -> if (e.pointerCount == 2) {
                val idx = if (e.actionIndex == 0) 1 else 0
                lastX = e.getX(idx); lastY = e.getY(idx); mode = 1; travel = 999f
            }
            MotionEvent.ACTION_UP -> {
                if (mode == 2) { Native.endDrag(); listener?.onDragEnd() }
                else if (mode == 1 && travel < 20f && e.eventTime - downT < 350) {
                    Native.pick(s(e.x), s(e.y)); listener?.onSelectionChanged()
                }
                mode = 0
            }
            MotionEvent.ACTION_CANCEL -> {
                if (mode == 2) { Native.endDrag(); listener?.onDragEnd() }
                mode = 0
            }
        }
        return true
    }

    private fun playTouch(e: MotionEvent): Boolean {
        val radius = 60f * resources.displayMetrics.density
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                val i = e.actionIndex; val id = e.getPointerId(i); val x = e.getX(i); val y = e.getY(i)
                if (x < width * 0.45f && stickId == -1) {
                    stickId = id; stickCx = x; stickCy = y; overlay?.show(x, y, radius)
                } else if (lookId == -1) {
                    lookId = id; lookX = x; lookY = y
                }
            }
            MotionEvent.ACTION_MOVE -> for (i in 0 until e.pointerCount) {
                val id = e.getPointerId(i); val x = e.getX(i); val y = e.getY(i)
                if (id == stickId) {
                    val vx = ((x - stickCx) / radius).coerceIn(-1f, 1f)
                    val vy = (-(y - stickCy) / radius).coerceIn(-1f, 1f)
                    Native.moveInput(vx, vy); overlay?.move(x, y)
                } else if (id == lookId) {
                    Native.look(x - lookX, y - lookY); lookX = x; lookY = y
                }
            }
            MotionEvent.ACTION_POINTER_UP -> {
                val id = e.getPointerId(e.actionIndex)
                if (id == stickId) { stickId = -1; Native.moveInput(0f, 0f); overlay?.hide() }
                else if (id == lookId) lookId = -1
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                stickId = -1; lookId = -1; Native.moveInput(0f, 0f); overlay?.hide()
            }
        }
        return true
    }
}
