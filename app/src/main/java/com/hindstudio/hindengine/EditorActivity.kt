package com.hindstudio.hindengine

import android.app.Activity
import android.app.ActivityManager
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.os.Debug
import android.os.Handler
import android.os.Looper
import android.provider.OpenableColumns
import android.text.TextUtils
import android.view.Gravity
import android.view.View
import android.view.WindowManager
import android.widget.Button
import android.widget.FrameLayout
import android.widget.HorizontalScrollView
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import java.io.File
import kotlin.math.max

/**
 * HIND ENGINE editor - landscape workspace (Unity-style):
 *   top bar (tools / undo / play)  |  Hierarchy | 3D viewport | Inspector  |  bottom dock (Assets / Scenes / Console / Settings)
 */
class EditorActivity : Activity(), EngineView.Listener {

    internal lateinit var dir: File
    internal var scene = "Main"
    private var loaded = false

    private lateinit var gl: EngineView
    private lateinit var joy: JoystickView
    private lateinit var statsView: TextView
    private lateinit var hintView: TextView
    private lateinit var hierBox: FrameLayout
    private lateinit var inspBox: FrameLayout
    private lateinit var bottomBox: FrameLayout
    private lateinit var strip: View
    private lateinit var toolsGroup: View
    private lateinit var undoBtn: Button
    private lateinit var redoBtn: Button
    private lateinit var playBtn: Button
    private lateinit var jumpBtn: Button
    private lateinit var hierarchy: HierarchyPanel
    private lateinit var inspector: InspectorPanel
    private lateinit var dock: BottomPanel
    private val toolBtns = ArrayList<Button>()
    private val axisBtns = ArrayList<Button>()
    private val stripBtns = LinkedHashMap<String, Button>()

    private val undoS = ArrayList<String>()
    private val redoS = ArrayList<String>()
    private var playing = false
    private var audio: AudioEngine? = null
    private val audioTick = object : Runnable {
        override fun run() { audio?.update(); drainScriptLog(); if (playing) h.postDelayed(this, 50) }
    }
    private var tool = 0
    private var axis = 0
    private var errShown = false
    private var lastLoggedModelErr = ""

    private val h = Handler(Looper.getMainLooper())
    private val saveR = Runnable { saveSceneNow() }
    internal val prefs by lazy { getSharedPreferences("hind", 0) }

    companion object { const val REQ_IMPORT = 77 }

    // ------------------------------------------------------------------ lifecycle
    override fun onCreate(b: Bundle?) {
        super.onCreate(b)
        val path = intent.getStringExtra("project")
        if (path == null) { finish(); return }
        dir = File(path)
        val am = getSystemService(ACTIVITY_SERVICE) as ActivityManager
        if (am.deviceConfigurationInfo.reqGlEsVersion < 0x30000) {
            Toast.makeText(this, L.t(this, "no_es3"), Toast.LENGTH_LONG).show()
            finish(); return
        }
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        goImmersive()
        Native.create()
        Native.setAssetRoot(Native.bytes(ProjectStore.assetsDir(dir).absolutePath))
        buildUi()
        applySettings()
        ConsoleLog.onChange = { h.post { if (::dock.isInitialized && dock.tab == "c" && bottomBox.visibility == View.VISIBLE) dock.refresh(); updateStripBadge() } }
        loadScene(ProjectStore.lastScene(dir))
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) goImmersive()
    }

    override fun onDestroy() {
        ConsoleLog.onChange = null
        super.onDestroy()
    }

    override fun onPause() {
        super.onPause()
        audio?.stop()
        if (!::gl.isInitialized) return
        h.removeCallbacks(saveR)
        saveSceneNow()
        gl.onPause()
    }

    override fun onResume() {
        super.onResume()
        if (!::gl.isInitialized) return
        gl.onResume()
        h.postDelayed({ checkGlError() }, 1500)
    }

    @Suppress("OVERRIDE_DEPRECATION")
    override fun onBackPressed() {
        when {
            playing -> setPlaying(false)
            else -> { saveSceneNow(); super.onBackPressed() }
        }
    }

    /** Moves the messages printed / raised by Lua scripts into the Console. */
    private fun drainScriptLog() {
        for (ln in Native.str(Native.takeScriptLog()).split('\n')) {
            if (ln.length < 2) continue
            if (ln.startsWith("E:")) ConsoleLog.error(ln.substring(2)) else ConsoleLog.info(ln.removePrefix("I:"))
        }
    }

    internal fun toast(s: String) = Toast.makeText(this, s, Toast.LENGTH_SHORT).show()

    private fun checkGlError() {
        val e = Native.str(Native.getError())
        if (e.isNotBlank() && !errShown) {
            errShown = true
            ConsoleLog.error(e)
            showDialog(dialogBuilder().setTitle(L.t(this, "gl_error")).setMessage(e).setPositiveButton(L.t(this, "ok"), null))
        } else if (e.isBlank() && !errShown) {
            errShown = true
            applySettings()                     // GL info (GPU name) is known now: refresh the automatic profile
            ConsoleLog.info(L.t(this, "gl_ok") + " — " + Native.str(Native.getGlInfo()))
            ConsoleLog.info(deviceSummary)
            if (dock.tab == "t") dock.refresh()
        }
    }

    // ------------------------------------------------------------------ UI
    private fun buildUi() {
        val dm = resources.displayMetrics
        val wDp = dm.widthPixels / dm.density
        val hDp = dm.heightPixels / dm.density
        val hierW = dp((wDp * 0.20f).coerceIn(150f, 230f).toInt())
        val inspW = dp((wDp * 0.28f).coerceIn(200f, 320f).toInt())
        val bottomH = dp((hDp * 0.40f).coerceIn(120f, 220f).toInt())

        // the workspace keeps the Unity arrangement (Hierarchy left, Inspector right) in both languages
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(C.BG)
            layoutDirection = View.LAYOUT_DIRECTION_LTR
            padForCutout(0)
        }

        // ---- top bar
        val top = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(6), dp(3), dp(6), dp(3))
        }
        top.addView(btn(L.t(this, "back"), false, 12f, 10, 5) { onBackPressed() })
        top.addView(tv(dir.name, 13f, C.TEXT, true).apply {
            setPadding(dp(8), 0, dp(8), 0); maxLines = 1; ellipsize = TextUtils.TruncateAt.END
        }, LinearLayout.LayoutParams(dp(110), -2))
        val tg = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        listOf("t_select", "t_move", "t_rotate", "t_scale").forEachIndexed { i, k ->
            val b = btn(L.t(this, k), false, 12f, 9, 5) { tool = i; Native.setTool(i); gl.tool = i; updateToolUi() }
            toolBtns.add(b); tg.addView(b, mlp())
        }
        tg.addView(View(this), LinearLayout.LayoutParams(dp(6), 1))
        listOf(L.t(this, "axis_free"), "X", "Y", "Z").forEachIndexed { i, s ->
            val b = btn(s, false, 12f, 9, 5) { axis = i; Native.setAxis(i); updateToolUi() }
            axisBtns.add(b); tg.addView(b, mlp())
        }
        tg.addView(View(this), LinearLayout.LayoutParams(dp(6), 1))
        tg.addView(btn(L.t(this, "focus"), false, 12f, 9, 5) { Native.focusSelected() }, mlp())
        undoBtn = btn(L.t(this, "undo"), false, 12f, 9, 5) { undo() }
        redoBtn = btn(L.t(this, "redo"), false, 12f, 9, 5) { redo() }
        tg.addView(undoBtn, mlp()); tg.addView(redoBtn, mlp())
        tg.addView(btn(L.t(this, "save"), false, 12f, 9, 5) { saveSceneNow(); toast(L.t(this, "saved")) }, mlp())
        toolsGroup = tg
        top.addView(HorizontalScrollView(this).apply { isHorizontalScrollBarEnabled = false; addView(tg) }, LinearLayout.LayoutParams(0, -2, 1f))
        playBtn = btn(L.t(this, "play"), true, 13f, 14, 5) { setPlaying(!playing) }
        top.addView(playBtn, LinearLayout.LayoutParams(-2, -2).apply { marginStart = dp(6) })
        root.addView(top, LinearLayout.LayoutParams(-1, -2))

        // ---- middle: hierarchy | viewport | inspector
        val middle = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        hierarchy = HierarchyPanel(this)
        hierBox = FrameLayout(this).apply { addView(hierarchy.view, FrameLayout.LayoutParams(-1, -1)) }
        middle.addView(hierBox, LinearLayout.LayoutParams(hierW, -1).apply { marginEnd = dp(1) })

        val viewport = FrameLayout(this)
        gl = EngineView(this).also { it.listener = this }
        joy = JoystickView(this)
        gl.overlay = joy
        viewport.addView(gl, FrameLayout.LayoutParams(-1, -1))
        viewport.addView(joy, FrameLayout.LayoutParams(-1, -1))
        statsView = tv("", 11f, C.TEXT).apply {
            background = rounded(0x88000000.toInt(), 6)
            setPadding(dp(6), dp(2), dp(6), dp(2))
        }
        viewport.addView(statsView, FrameLayout.LayoutParams(-2, -2, Gravity.TOP or Gravity.START).apply { topMargin = dp(6); marginStart = dp(6) })
        hintView = tv("", 11f, C.MUTED).apply {
            background = rounded(0x88000000.toInt(), 6)
            setPadding(dp(6), dp(2), dp(6), dp(2))
        }
        viewport.addView(hintView, FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM or Gravity.START).apply { bottomMargin = dp(6); marginStart = dp(6) })
        jumpBtn = btn(L.t(this, "jump"), true, 15f) { Native.jump() }.apply { visibility = View.GONE }
        viewport.addView(jumpBtn, FrameLayout.LayoutParams(dp(84), dp(84), Gravity.BOTTOM or Gravity.END).apply {
            marginEnd = dp(24); bottomMargin = dp(24)
        })
        middle.addView(viewport, LinearLayout.LayoutParams(0, -1, 1f))

        inspector = InspectorPanel(this)
        inspBox = FrameLayout(this).apply { addView(inspector.view, FrameLayout.LayoutParams(-1, -1)) }
        middle.addView(inspBox, LinearLayout.LayoutParams(inspW, -1).apply { marginStart = dp(1) })
        root.addView(middle, LinearLayout.LayoutParams(-1, 0, 1f))

        // ---- bottom dock + tab strip
        dock = BottomPanel(this)
        bottomBox = FrameLayout(this).apply { visibility = View.GONE; addView(dock.view, FrameLayout.LayoutParams(-1, -1)) }
        root.addView(bottomBox, LinearLayout.LayoutParams(-1, bottomH).apply { topMargin = dp(1) })
        val st = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; setPadding(dp(4), dp(2), dp(4), dp(3)) }
        listOf("h" to "tab_h", "i" to "tab_i", "a" to "tab_a", "s" to "tab_s", "c" to "tab_c", "t" to "tab_set").forEach { (key, label) ->
            val b = btn(L.t(this, label), false, 11f, 6, 4) { onStripTab(key) }
            stripBtns[key] = b
            st.addView(b, LinearLayout.LayoutParams(0, -2, 1f).apply { marginStart = dp(2); marginEnd = dp(2) })
        }
        strip = st
        root.addView(st, LinearLayout.LayoutParams(-1, -2))

        setContentView(root)
        applyPanelVisibility()
        updateToolUi()
        updateUndoUi()
    }

    private fun mlp() = LinearLayout.LayoutParams(-2, -2).apply { marginEnd = dp(3); marginStart = dp(3) }

    private fun updateToolUi() {
        toolBtns.forEachIndexed { i, b -> b.setActive(i == tool) }
        axisBtns.forEachIndexed { i, b -> b.setActive(i == axis) }
    }

    private fun updateUndoUi() {
        undoBtn.alpha = if (undoS.isEmpty()) 0.4f else 1f
        redoBtn.alpha = if (redoS.isEmpty()) 0.4f else 1f
    }

    // ---- panels
    private fun onStripTab(key: String) {
        when (key) {
            "h" -> prefs.edit().putBoolean("show_h", !prefs.getBoolean("show_h", true)).apply()
            "i" -> prefs.edit().putBoolean("show_i", !prefs.getBoolean("show_i", true)).apply()
            else -> {
                val open = prefs.getBoolean("show_b", false) && prefs.getString("b_tab", "a") == key
                prefs.edit().putBoolean("show_b", !open).putString("b_tab", key).apply()
            }
        }
        applyPanelVisibility()
    }

    private fun applyPanelVisibility() {
        val showH = prefs.getBoolean("show_h", true)
        val showI = prefs.getBoolean("show_i", true)
        val showB = prefs.getBoolean("show_b", false)
        val tab = prefs.getString("b_tab", "a") ?: "a"
        hierBox.visibility = if (showH) View.VISIBLE else View.GONE
        inspBox.visibility = if (showI) View.VISIBLE else View.GONE
        bottomBox.visibility = if (showB) View.VISIBLE else View.GONE
        stripBtns["h"]?.setActive(showH)
        stripBtns["i"]?.setActive(showI)
        for (k in listOf("a", "s", "c", "t")) stripBtns[k]?.setActive(showB && tab == k)
        if (showB) dock.show(tab)
        if (showH) hierarchy.refresh()
        if (showI) inspector.rebuild()
        updateStripBadge()
    }

    private fun updateStripBadge() {
        val n = ConsoleLog.errorCount()
        stripBtns["c"]?.text = L.t(this, "tab_c") + if (n > 0) " ($n)" else ""
    }

    internal fun refreshHierarchy() { if (hierBox.visibility == View.VISIBLE) hierarchy.refresh() }
    internal fun refreshAll() {
        refreshHierarchy()
        if (inspBox.visibility == View.VISIBLE) inspector.rebuild()
    }
    internal fun onSelectionChangedFromUi() { refreshAll() }

    internal fun showParentPicker(id: Int) {
        val rows = parseTree()
        val bad = HashSet<Int>()
        bad.add(id)
        var grew = true
        while (grew) {   // id + every descendant can't become its own parent
            grew = false
            for (r in rows) if (r.parent in bad && bad.add(r.id)) grew = true
        }
        val cand = rows.filter { it.id !in bad }
        val labels = ArrayList<String>()
        labels.add(L.t(this, "root"))
        for (r in cand) labels.add("  ".repeat(r.depth.coerceAtMost(6)) + r.name)
        showDialog(dialogBuilder().setTitle(L.t(this, "set_parent")).setItems(labels.toTypedArray()) { _, i ->
            val np = if (i == 0) 0 else cand[i - 1].id
            snap()
            if (Native.setParent(id, np)) { markDirty(); refreshAll() } else toast(L.t(this, "no_children_parent"))
        })
    }

    // ------------------------------------------------------------------ assets / prefabs / models
    internal fun saveSelectedAsPrefab() {
        val id = Native.getSelected()
        if (id < 0) { toast(L.t(this, "nothing")); return }
        askText(L.t(this, "prefab_name"), Native.str(Native.getName(id))) { n ->
            val saved = ProjectStore.writePrefab(dir, n, Native.savePrefab(id))
            if (saved != null) { toast(L.t(this, "prefab_saved") + ": " + saved); ConsoleLog.info("Prefab saved: $saved"); if (dock.tab == "a") dock.refresh() }
            else { toast(L.t(this, "prefab_fail")); ConsoleLog.error("Prefab failed: $n") }
        }
    }

    internal fun instantiatePrefabFile(f: File) {
        val data = try { f.readBytes() } catch (e: Exception) { ByteArray(0) }
        snap()
        val id = Native.instantiatePrefab(data)
        if (id < 0) { toast(L.t(this, "prefab_fail")); ConsoleLog.error("Prefab invalid: ${f.name}"); return }
        markDirty(); refreshAll(); preloadModels()
        ConsoleLog.info("Prefab instantiated: ${f.name}")
    }

    internal fun addModelFile(f: File) {
        snap()
        toast(L.t(this, "adding_model"))
        Thread {
            val id = Native.addModel(Native.bytes(f.name), Native.bytes(f.nameWithoutExtension))
            val err = Native.str(Native.getModelError())
            runOnUiThread {
                if (id < 0) { showModelError(err) } else { markDirty(); ConsoleLog.info("Model added: ${f.name}") }
                refreshAll()
            }
        }.start()
    }

    private fun showModelError(err: String) {
        val e = err.ifBlank { "?" }
        ConsoleLog.error(e)
        showDialog(dialogBuilder().setTitle(L.t(this, "model_err")).setMessage(e).setPositiveButton(L.t(this, "ok"), null))
    }

    private fun preloadModels() {
        Thread {
            val bad = Native.preloadModels()
            if (bad > 0) {
                val err = Native.str(Native.getModelError())
                runOnUiThread { showModelError(err) }
            }
        }.start()
    }

    @Suppress("OVERRIDE_DEPRECATION")
    override fun onActivityResult(req: Int, res: Int, data: Intent?) {
        super.onActivityResult(req, res, data)
        val uri = data?.data
        if (req == REQ_IMPORT && res == RESULT_OK && uri != null) importAsset(uri)
    }

    private fun importAsset(uri: Uri) {
        Thread {
            try {
                var name = "asset"
                contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use {
                    if (it.moveToFirst()) name = it.getString(0) ?: name
                }
                name = ProjectStore.sanitize(name).ifEmpty { "asset" }
                var out = File(ProjectStore.assetsDir(dir), name)
                if (out.exists()) out = File(ProjectStore.assetsDir(dir), "${System.currentTimeMillis()}_$name")
                contentResolver.openInputStream(uri)?.use { i -> out.outputStream().use { o -> i.copyTo(o) } }
                    ?: throw IllegalStateException("cannot open file")
                runOnUiThread {
                    toast(L.t(this, "imported") + ": " + out.name)
                    ConsoleLog.info("Imported: ${out.name}")
                    if (dock.tab == "a") dock.refresh()
                }
            } catch (e: Exception) {
                val m = e.message ?: e.javaClass.simpleName
                runOnUiThread { toast(L.t(this, "import_fail") + ": " + m); ConsoleLog.error("Import failed: $m") }
            }
        }.start()
    }

    // ------------------------------------------------------------------ settings
    private var dyn: DynamicResolution? = null
    private var shownScale = 1f

    /** Applies quality / FPS / dynamic-resolution settings. "Auto" picks everything from the detected device. */
    internal fun applySettings() {
        val info = DeviceProfile.detect(this)
        val q = prefs.getInt("q", DeviceProfile.AUTO)
        val wanted = if (prefs.contains("fps")) prefs.getInt("fps", 60) else null
        val st = if (q == DeviceProfile.AUTO) DeviceProfile.auto(info) else DeviceProfile.manual(q, info, wanted ?: 60)
        val fps = if (q == DeviceProfile.AUTO && wanted != null) DeviceProfile.clampFps(wanted, info.refreshHz) else st.fpsCap
        val shadowRes = if (prefs.getBoolean("shadows", true)) st.shadowRes else 0
        gl.setRenderScale(st.renderScale)
        shownScale = st.renderScale
        gl.fpsCap = fps
        gl.refreshHz = info.refreshHz.toFloat()
        val lp = window.attributes
        lp.preferredRefreshRate = fps.toFloat()
        window.attributes = lp
        Native.setOptions(prefs.getBoolean("grid", true), prefs.getBoolean("fog", false))
        Native.setQuality(shadowRes, st.maxTex)
        Native.setPostFx(st.bloom && prefs.getBoolean("bloom", true))
        dyn = if (prefs.getBoolean("dyn", true)) DynamicResolution(fps, max(0.4f, st.renderScale * 0.55f), st.renderScale) else null
        statsView.visibility = if (prefs.getBoolean("stats", true)) View.VISIBLE else View.GONE
        gl.onStats = { f ->
            val rt = Runtime.getRuntime()
            val mb = (Debug.getNativeHeapAllocatedSize() + rt.totalMemory() - rt.freeMemory()) / 1048576
            dyn?.update(f)?.let { ns -> shownScale = ns; gl.setRenderScale(ns) }
            statsView.text = "FPS $f • ${mb}MB • ${L.t(this, "res_scale")} ${(shownScale * 100).toInt()}%"
            val w = Native.str(Native.takeWarning())
            if (w.isNotBlank()) ConsoleLog.warn(w)
        }
        deviceSummary = DeviceProfile.describe(info) + "  →  " + (if (q == DeviceProfile.AUTO) "Auto/" else "") +
            listOf("Low", "Medium", "High")[st.quality] + " @${fps}fps"
    }

    internal var deviceSummary = ""

    internal fun toggleLanguage() {
        saveSceneNow(); L.setAr(this, !L.ar(this)); recreate()
    }

    // ------------------------------------------------------------------ scenes / save / undo
    private fun loadScene(name: String) {
        val bytes = ProjectStore.readScene(dir, name)
        Native.clear()
        if (bytes == null || !Native.deserialize(bytes, true)) {
            loaded = false
            Native.clear()
            toast(L.t(this, "load_fail") + ": " + name)
            ConsoleLog.error("Scene failed to load: $name")
            return
        }
        scene = name
        loaded = true
        ProjectStore.setLastScene(dir, name)
        undoS.clear(); redoS.clear(); updateUndoUi()
        refreshAll()
        if (::dock.isInitialized && dock.tab == "s") dock.refresh()
        preloadModels()
        ConsoleLog.info(L.t(this, "scene_opened") + ": " + name + " (" + Native.count() + " " + L.t(this, "objects") + ")")
    }

    internal fun switchScene(name: String) {
        saveSceneNow()
        loadScene(name)
        if (dock.tab == "s") dock.refresh()
    }

    internal fun deleteCurrentScene() {
        val others = ProjectStore.scenes(dir).filter { it != scene }
        if (others.isEmpty()) { toast(L.t(this, "last_scene")); return }
        val dead = scene
        loaded = false                      // do not re-save the scene we are deleting
        ProjectStore.deleteScene(dir, dead)
        loadScene(others.first())
        dock.refresh()
    }

    internal fun saveSceneNow() {
        if (!loaded) return
        try { ProjectStore.writeScene(dir, scene, Native.serialize()) } catch (e: Exception) {
            toast("Save failed: ${e.message}"); ConsoleLog.error("Save failed: ${e.message}")
        }
    }

    internal fun markDirty() {
        h.removeCallbacks(saveR)
        h.postDelayed(saveR, 1200)
    }

    private fun stripCam(s: String) = s.substringAfter('\n').substringAfter('\n')

    internal fun snap() {
        val s = Native.str(Native.serialize())
        if (undoS.isNotEmpty() && stripCam(undoS[undoS.size - 1]) == stripCam(s)) return
        undoS.add(s)
        if (undoS.size > 60) undoS.removeAt(0)
        redoS.clear()
        updateUndoUi()
    }

    private fun undo() {
        val cur = Native.str(Native.serialize())
        while (undoS.isNotEmpty() && stripCam(undoS[undoS.size - 1]) == stripCam(cur)) undoS.removeAt(undoS.size - 1)
        if (undoS.isEmpty()) { updateUndoUi(); return }
        redoS.add(cur)
        Native.deserialize(Native.bytes(undoS.removeAt(undoS.size - 1)), false)
        afterRestore()
    }

    private fun redo() {
        if (redoS.isEmpty()) return
        undoS.add(Native.str(Native.serialize()))
        Native.deserialize(Native.bytes(redoS.removeAt(redoS.size - 1)), false)
        afterRestore()
    }

    private fun afterRestore() { markDirty(); updateUndoUi(); refreshAll() }

    // ------------------------------------------------------------------ play mode
    private fun setPlaying(p: Boolean) {
        if (p) saveSceneNow()
        playing = p
        gl.playing = p
        Native.setPlay(p)
        val edit = if (p) View.GONE else View.VISIBLE
        toolsGroup.visibility = edit
        strip.visibility = edit
        if (p) { hierBox.visibility = View.GONE; inspBox.visibility = View.GONE; bottomBox.visibility = View.GONE }
        else applyPanelVisibility()
        jumpBtn.visibility = if (p) View.VISIBLE else View.GONE
        hintView.text = if (p) L.t(this, "play_hint") else ""
        hintView.visibility = if (p) View.VISIBLE else View.GONE
        playBtn.text = L.t(this, if (p) "stop" else "play")
        h.removeCallbacks(audioTick)
        drainScriptLog()
        audio?.release(); audio = null
        if (p) { audio = AudioEngine(ProjectStore.assetsDir(dir)); h.post(audioTick) }
        else refreshAll()                       // objects return to their saved transforms
        ConsoleLog.info(L.t(this, if (p) "play_started" else "play_stopped"))
    }

    // ------------------------------------------------------------------ EngineView.Listener
    override fun onSelectionChanged() { refreshAll() }
    override fun onDragStart() { snap() }
    override fun onDragEnd() { markDirty(); inspector.refreshValues() }
}
