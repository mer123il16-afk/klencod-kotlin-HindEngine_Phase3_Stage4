package com.hindstudio.hindengine

import android.content.Intent
import android.view.Gravity
import android.view.View
import android.widget.LinearLayout
import android.widget.ScrollView
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import kotlin.math.max

/** Bottom dock (Unity-style): Assets, Scenes, Console and Settings tabs. */
class BottomPanel(private val ed: EditorActivity) {
    val view = LinearLayout(ed).apply { orientation = LinearLayout.VERTICAL; setBackgroundColor(C.PANEL) }
    private val body = LinearLayout(ed).apply { orientation = LinearLayout.VERTICAL; setPadding(ed.dp(10), ed.dp(6), ed.dp(10), ed.dp(8)) }
    var tab = "a"
        private set
    private var assetFilter = 0   // 0 all, 1 models, 2 prefabs

    init {
        view.addView(ScrollView(ed).apply { addView(body) }, LinearLayout.LayoutParams(-1, -1))
    }

    fun show(t: String) { tab = t; refresh() }

    fun refresh() {
        body.removeAllViews()
        when (tab) {
            "a" -> assets()
            "s" -> scenes()
            "c" -> console()
            "t" -> settings()
        }
    }

    // ------------------------------------------------------------ assets
    private fun assets() {
        val bar = LinearLayout(ed).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        bar.addView(ed.btn(L.t(ed, "import_asset"), true, 12f, 10, 5) {
            val i = Intent(Intent.ACTION_OPEN_DOCUMENT).apply { addCategory(Intent.CATEGORY_OPENABLE); type = "*/*" }
            ed.startActivityForResult(i, EditorActivity.REQ_IMPORT)
        })
        bar.addView(ed.btn(L.t(ed, "save_prefab"), false, 12f, 10, 5) { ed.saveSelectedAsPrefab() },
            LinearLayout.LayoutParams(-2, -2).apply { marginStart = ed.dp(6) })
        bar.addView(ed.btn(L.t(ed, "new_script"), false, 12f, 10, 5) {
            ed.askText(L.t(ed, "script_name"), "NewScript") { n ->
                val base = ProjectStore.sanitize(n).removeSuffix(".lua")
                if (base.isNotEmpty()) {
                    var f = File(ProjectStore.assetsDir(ed.dir), "$base.lua")
                    var k = 2
                    while (f.exists()) { f = File(ProjectStore.assetsDir(ed.dir), "$base $k.lua"); k++ }
                    f.writeText(SCRIPT_TEMPLATE)
                    refresh()
                    editScript(f)
                }
            }
        }, LinearLayout.LayoutParams(-2, -2).apply { marginStart = ed.dp(6) })
        bar.addView(View(ed), LinearLayout.LayoutParams(0, 1, 1f))
        listOf("f_all", "f_models", "f_prefabs").forEachIndexed { i, k ->
            bar.addView(ed.btn(L.t(ed, k), false, 11f, 8, 4) { assetFilter = i; refresh() }.apply { setActive(i == assetFilter) },
                LinearLayout.LayoutParams(-2, -2).apply { marginStart = ed.dp(4) })
        }
        body.addView(bar, LinearLayout.LayoutParams(-1, -2))
        body.addView(ed.tv(L.t(ed, "assets_note"), 10f, C.MUTED).apply { setPadding(0, ed.dp(4), 0, ed.dp(4)) })
        val all = ProjectStore.assetsDir(ed.dir).listFiles()?.sortedBy { it.name.lowercase() } ?: emptyList()
        val files = all.filter {
            when (assetFilter) { 1 -> isModel(it); 2 -> isPrefab(it); else -> true }
        }
        if (files.isEmpty()) body.addView(ed.tv(L.t(ed, "no_assets"), 13f, C.MUTED))
        for (f in files) {
            val row = LinearLayout(ed).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                background = ed.rounded(C.PANEL2, 8)
                setPadding(ed.dp(10), ed.dp(6), ed.dp(8), ed.dp(6))
            }
            val kind = if (isModel(f)) "▲ " else if (isPrefab(f)) "◆ " else if (isScript(f)) "ƒ " else "• "
            row.addView(ed.tv(kind + f.name, 12f, C.TEXT).apply { maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END },
                LinearLayout.LayoutParams(0, -2, 1f))
            row.addView(ed.tv("${max(1L, f.length() / 1024)} KB", 10f, C.MUTED))
            if (isModel(f)) row.addView(ed.btn(L.t(ed, "add_to_scene"), true, 11f, 8, 3) { ed.addModelFile(f) },
                LinearLayout.LayoutParams(-2, -2).apply { marginStart = ed.dp(6) })
            if (isPrefab(f)) row.addView(ed.btn(L.t(ed, "instantiate"), true, 11f, 8, 3) { ed.instantiatePrefabFile(f) },
                LinearLayout.LayoutParams(-2, -2).apply { marginStart = ed.dp(6) })
            if (isScript(f)) row.addView(ed.btn(L.t(ed, "edit_script"), true, 11f, 8, 3) { editScript(f) },
                LinearLayout.LayoutParams(-2, -2).apply { marginStart = ed.dp(6) })
            row.addView(ed.btn("✕", false, 11f, 8, 3) {
                ed.showDialog(ed.dialogBuilder().setMessage(L.t(ed, "delete_asset") + "\n" + f.name)
                    .setPositiveButton(L.t(ed, "delete")) { _, _ -> f.delete(); ConsoleLog.info("Deleted asset: ${f.name}"); refresh() }
                    .setNegativeButton(L.t(ed, "cancel"), null))
            }, LinearLayout.LayoutParams(-2, -2).apply { marginStart = ed.dp(4) })
            body.addView(row, LinearLayout.LayoutParams(-1, -2).apply { topMargin = ed.dp(4) })
        }
    }

    private fun isModel(f: File) = f.extension.lowercase() in listOf("glb", "gltf")
    private fun isPrefab(f: File) = f.extension.lowercase() == "hprefab"
    private fun isScript(f: File) = f.extension.lowercase() == "lua"

    /** Simple on-device Lua editor (monospace text box + Save). */
    private fun editScript(f: File) {
        if (f.length() > 200_000) { ed.toast(L.t(ed, "script_too_big")); return }
        val et = android.widget.EditText(ed).apply {
            setText(f.readText())
            typeface = android.graphics.Typeface.MONOSPACE
            textSize = 12f
            setTextColor(C.TEXT)
            gravity = Gravity.TOP or Gravity.START
            inputType = android.text.InputType.TYPE_CLASS_TEXT or android.text.InputType.TYPE_TEXT_FLAG_MULTI_LINE or
                android.text.InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
            setHorizontallyScrolling(true)
            background = ed.rounded(C.PANEL2, 8)
            setPadding(ed.dp(8), ed.dp(8), ed.dp(8), ed.dp(8))
            minLines = 8
        }
        val box = LinearLayout(ed).apply { setPadding(ed.dp(14), ed.dp(4), ed.dp(14), 0); addView(et, LinearLayout.LayoutParams(-1, -2)) }
        ed.showDialog(ed.dialogBuilder().setTitle(f.name).setView(box)
            .setPositiveButton(L.t(ed, "save")) { _, _ ->
                f.writeText(et.text.toString())
                ConsoleLog.info(L.t(ed, "script_saved") + ": " + f.name)
                ed.toast(L.t(ed, "script_saved"))
            }
            .setNegativeButton(L.t(ed, "cancel"), null))
    }

    // ------------------------------------------------------------ scenes
    private fun scenes() {
        body.addView(ed.btn(L.t(ed, "new_scene"), true, 12f, 10, 5) {
            ed.askText(L.t(ed, "scene_name"), "Scene") { n ->
                val created = ProjectStore.createScene(ed.dir, n)
                if (created != null) ed.switchScene(created)
            }
        }, LinearLayout.LayoutParams(-2, -2))
        val start = ProjectStore.startScene(ed.dir)
        for (s in ProjectStore.scenes(ed.dir)) {
            val cur = s == ed.scene
            val label = s + (if (cur) "  ${L.t(ed, "current")}" else "") + (if (s == start) "  ★ ${L.t(ed, "start_mark")}" else "")
            val row = ed.tv(label, 13f, C.TEXT, cur).apply {
                background = ed.rounded(if (cur) 0x66FF7A00 else C.PANEL2, 8)
                setPadding(ed.dp(12), ed.dp(9), ed.dp(12), ed.dp(9))
                setOnClickListener { sceneMenu(s, cur) }
            }
            body.addView(row, LinearLayout.LayoutParams(-1, -2).apply { topMargin = ed.dp(4) })
        }
    }

    private fun sceneMenu(s: String, cur: Boolean) {
        val acts = ArrayList<Pair<String, () -> Unit>>()
        if (!cur) acts.add(L.t(ed, "open_scene") to { ed.switchScene(s) })
        acts.add(L.t(ed, "set_start") to { ProjectStore.setStartScene(ed.dir, s); refresh() })
        acts.add(L.t(ed, "rename_scene") to {
            ed.askText(L.t(ed, "scene_name"), s) { n ->
                if (cur) ed.saveSceneNow()
                val r = ProjectStore.renameScene(ed.dir, s, n)
                if (r != null) { if (cur) ed.scene = r; refresh() } else ed.toast(L.t(ed, "import_fail"))
            }
        })
        acts.add(L.t(ed, "dup_scene") to {
            if (cur) ed.saveSceneNow()
            ProjectStore.duplicateScene(ed.dir, s); refresh()
        })
        acts.add(L.t(ed, "del_scene") to {
            if (ProjectStore.scenes(ed.dir).size <= 1) ed.toast(L.t(ed, "last_scene"))
            else ed.showDialog(ed.dialogBuilder().setMessage(L.t(ed, "confirm_delete") + "\n" + s)
                .setPositiveButton(L.t(ed, "delete")) { _, _ ->
                    if (cur) ed.deleteCurrentScene() else { ProjectStore.deleteScene(ed.dir, s); refresh() }
                }
                .setNegativeButton(L.t(ed, "cancel"), null))
        })
        ed.showDialog(ed.dialogBuilder().setTitle(s).setItems(acts.map { it.first }.toTypedArray()) { _, i -> acts[i].second() })
    }

    // ------------------------------------------------------------ console
    private fun console() {
        val items = ConsoleLog.snapshot()
        body.addView(ed.btn(L.t(ed, "clear"), false, 11f, 10, 4) { ConsoleLog.clear() }, LinearLayout.LayoutParams(-2, -2))
        if (items.isEmpty()) body.addView(ed.tv(L.t(ed, "log_empty"), 12f, C.MUTED).apply { setPadding(0, ed.dp(6), 0, 0) })
        val df = SimpleDateFormat("HH:mm:ss", Locale.US)
        for (e in items.asReversed()) {
            val color = when (e.level) { ConsoleLog.ERROR -> 0xFFFF6B6B.toInt(); ConsoleLog.WARN -> 0xFFFFC857.toInt(); else -> C.TEXT }
            val mark = when (e.level) { ConsoleLog.ERROR -> "✖ "; ConsoleLog.WARN -> "⚠ "; else -> "• " }
            body.addView(ed.tv("${df.format(Date(e.time))}  $mark${e.msg}", 11f, color).apply {
                setPadding(0, ed.dp(3), 0, ed.dp(3)); setTextIsSelectable(true)
            })
        }
    }

    // ------------------------------------------------------------ settings
    private fun segRow(label: String, options: List<String>, selected: Int, onPick: (Int) -> Unit) {
        body.addView(ed.tv(label, 12f, C.MUTED).apply { setPadding(0, ed.dp(6), 0, ed.dp(3)) })
        val row = LinearLayout(ed).apply { orientation = LinearLayout.HORIZONTAL }
        options.forEachIndexed { i, s ->
            row.addView(ed.btn(s, false, 12f, 10, 5) { onPick(i); ed.applySettings(); refresh() }.apply { setActive(i == selected) },
                LinearLayout.LayoutParams(0, -2, 1f).apply { marginEnd = ed.dp(3); marginStart = ed.dp(3) })
        }
        body.addView(row)
    }

    private fun settings() {
        val p = ed.prefs
        val on = L.t(ed, "on"); val off = L.t(ed, "off")
        body.addView(ed.tv(L.t(ed, "device") + ": " + ed.deviceSummary, 10f, C.MUTED))
        val qVals = listOf(DeviceProfile.AUTO, 0, 1, 2)
        segRow(L.t(ed, "quality"), listOf(L.t(ed, "q_auto"), L.t(ed, "low"), L.t(ed, "med"), L.t(ed, "high")),
            qVals.indexOf(p.getInt("q", DeviceProfile.AUTO)).coerceAtLeast(0)) { p.edit().putInt("q", qVals[it]).apply() }
        val hz = DeviceProfile.detect(ed).refreshHz
        val fpsList = DeviceProfile.allowedFps(hz)
        segRow(L.t(ed, "fps_cap"), fpsList.map { it.toString() }, fpsList.indexOf(DeviceProfile.clampFps(p.getInt("fps", 60), hz)).coerceAtLeast(0)) {
            p.edit().putInt("fps", fpsList[it]).apply()
        }
        segRow(L.t(ed, "dyn_res"), listOf(on, off), if (p.getBoolean("dyn", true)) 0 else 1) { p.edit().putBoolean("dyn", it == 0).apply() }
        segRow(L.t(ed, "bloom"), listOf(on, off), if (p.getBoolean("bloom", true)) 0 else 1) { p.edit().putBoolean("bloom", it == 0).apply() }
        segRow(L.t(ed, "shadows"), listOf(on, off), if (p.getBoolean("shadows", true)) 0 else 1) { p.edit().putBoolean("shadows", it == 0).apply() }
        segRow(L.t(ed, "grid"), listOf(on, off), if (p.getBoolean("grid", true)) 0 else 1) { p.edit().putBoolean("grid", it == 0).apply() }
        segRow(L.t(ed, "fog"), listOf(on, off), if (p.getBoolean("fog", false)) 0 else 1) { p.edit().putBoolean("fog", it == 0).apply() }
        segRow(L.t(ed, "stats"), listOf(on, off), if (p.getBoolean("stats", true)) 0 else 1) { p.edit().putBoolean("stats", it == 0).apply() }
        body.addView(ed.tv(L.t(ed, "language"), 12f, C.MUTED).apply { setPadding(0, ed.dp(6), 0, ed.dp(3)) })
        body.addView(ed.btn(L.t(ed, "lang_btn"), false, 12f, 12, 5) { ed.toggleLanguage() }, LinearLayout.LayoutParams(-2, -2))
    }

    companion object {
        const val SCRIPT_TEMPLATE = """-- HIND ENGINE script (Lua). Callbacks: onStart(), onUpdate(dt)
-- API: self (this object), find(name), findWithTag(tag), instantiate(prefab, x, y, z), log(...),
--      Time.delta / Time.time, Input.moveX / moveY / jump, Player.getPosition()
-- Object methods: getPosition/setPosition/translate, getRotation/setRotation, getScale/setScale, lookAt, distanceTo,
--      setActive/isActive, getName/getTag, getVelocity/setVelocity, destroy, moveTo/stopAgent/hasArrived
function onStart()
  log("Hello from " .. self:getName())
end

function onUpdate(dt)
  self:setRotation(0, Time.time * 90, 0)
end
"""
    }
}
