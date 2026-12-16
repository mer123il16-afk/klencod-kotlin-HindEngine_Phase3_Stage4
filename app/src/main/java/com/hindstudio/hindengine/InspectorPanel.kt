package com.hindstudio.hindengine

import android.content.res.ColorStateList
import android.graphics.Color
import android.text.InputType
import android.view.Gravity
import android.view.View
import android.view.inputmethod.EditorInfo
import android.widget.CheckBox
import android.widget.EditText
import android.widget.HorizontalScrollView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.TextView

/** One property line of Engine::describe(): P key kind value min max extra. */
class PropLine(val key: String, val kind: Char, val value: String, val min: Float, val max: Float, val extra: String)
class CompBlock(val index: Int, val name: String, val removable: Boolean, val props: ArrayList<PropLine> = ArrayList())
class ObjDesc(val id: Int, val name: String, val tag: String, val active: Boolean, val parent: Int, val parentName: String,
              val comps: ArrayList<CompBlock>)

fun parseDescribe(text: String): ObjDesc? {
    var go: ObjDesc? = null
    var cur: CompBlock? = null
    for (ln in text.split('\n')) {
        if (ln.isEmpty()) continue
        val f = ln.split('\t')
        when (f[0]) {
            "GO" -> if (f.size >= 7) go = ObjDesc(f[1].toIntOrNull() ?: -1, f[2], f[3], f[4] == "1", f[5].toIntOrNull() ?: 0, f[6], ArrayList())
            "COMP" -> if (go != null && f.size >= 4) { cur = CompBlock(f[1].toIntOrNull() ?: 0, f[2], f[3] == "1"); go.comps.add(cur) }
            "P" -> if (cur != null && f.size >= 7)
                cur.props.add(PropLine(f[1], f[2][0], f[3], f[4].toFloatOrNull() ?: 0f, f[5].toFloatOrNull() ?: 0f, f[6]))
        }
    }
    return go
}

/** Right panel (Unity-style Inspector): built from the component descriptions the engine reports. */
class InspectorPanel(private val ed: EditorActivity) {
    val view = LinearLayout(ed).apply { orientation = LinearLayout.VERTICAL; setBackgroundColor(C.PANEL) }
    private val body = LinearLayout(ed).apply { orientation = LinearLayout.VERTICAL; setPadding(ed.dp(8), ed.dp(2), ed.dp(8), ed.dp(8)) }
    private var objId = -1
    private val updaters = HashMap<String, (String) -> Unit>()
    private var nameField: EditText? = null
    private var activeBox: CheckBox? = null

    init {
        view.addView(ed.tv(L.t(ed, "inspector"), 12f, C.MUTED, true).apply { setPadding(ed.dp(8), ed.dp(8), ed.dp(8), ed.dp(4)) })
        view.addView(ScrollView(ed).apply { addView(body) }, LinearLayout.LayoutParams(-1, 0, 1f))
    }

    private fun label(key: String): String {
        val t = L.t(ed, "p_$key")
        return if (t == "p_$key") key else t
    }
    private fun optionLabel(o: String): String {
        val t = L.t(ed, "o_$o")
        return if (t == "o_$o") o else t
    }

    // ------------------------------------------------------------ build
    fun rebuild() {
        body.removeAllViews()
        updaters.clear()
        nameField = null; activeBox = null
        val id = Native.getSelected()
        val d = if (id >= 0) parseDescribe(Native.str(Native.describe(id))) else null
        if (d == null) {
            objId = -1
            body.addView(ed.tv(L.t(ed, "env_hint"), 12f, C.MUTED).apply { setPadding(0, ed.dp(8), 0, 0) })
            component(envBlock())
            return
        }
        objId = d.id
        header(d)
        for (c in d.comps) component(c)
        body.addView(ed.btn(L.t(ed, "add_component"), true, 12f) { showAddComponent() },
            LinearLayout.LayoutParams(-1, -2).apply { topMargin = ed.dp(10) })
    }

    /** Scene environment as a pseudo component (index -1): sky, fog, exposure, ambient, bloom. */
    private fun envBlock(): CompBlock {
        val b = CompBlock(-1, "Environment", false)
        for (ln in Native.str(Native.describeEnv()).split('\n')) {
            val f = ln.split('\t')
            if (f.size >= 7 && f[0] == "P") b.props.add(PropLine(f[1], f[2][0], f[3], f[4].toFloatOrNull() ?: 0f, f[5].toFloatOrNull() ?: 0f, f[6]))
        }
        return b
    }

    /** Writes a value to the selected object's component, or to the scene environment when [ci] is -1. */
    private fun setValue(ci: Int, key: String, v: String): Boolean =
        if (ci < 0) Native.setEnvProp(Native.bytes(key), Native.bytes(v))
        else objId >= 0 && Native.setProp(objId, ci, Native.bytes(key), Native.bytes(v))

    /** Re-reads the values from the engine without rebuilding (keeps keyboard focus). */
    fun refreshValues() {
        val id = Native.getSelected()
        if (id < 0 && objId < 0) {
            for (p in envBlock().props) updaters["-1:${p.key}"]?.invoke(p.value)
            return
        }
        if (id < 0 || id != objId) return
        val d = parseDescribe(Native.str(Native.describe(id))) ?: return
        for (c in d.comps) for (p in c.props) updaters["${c.index}:${p.key}"]?.invoke(p.value)
        if (nameField?.hasFocus() != true && nameField?.text?.toString() != d.name) nameField?.setText(d.name)
        if (activeBox?.isChecked != d.active) activeBox?.isChecked = d.active
    }

    private fun header(d: ObjDesc) {
        val row = LinearLayout(ed).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        val cb = CheckBox(ed).apply {
            isChecked = d.active
            buttonTintList = ColorStateList.valueOf(C.ORANGE)
            setOnCheckedChangeListener { b, on ->
                if (b.isPressed) { ed.snap(); Native.setActive(d.id, on); ed.markDirty(); ed.refreshHierarchy() }
            }
        }
        activeBox = cb
        row.addView(cb)
        val et = EditText(ed).apply {
            setText(d.name)
            setTextColor(C.TEXT); textSize = 14f; setSingleLine(true)
            imeOptions = EditorInfo.IME_ACTION_DONE
            background = ed.rounded(C.PANEL2, 8); setPadding(ed.dp(8), ed.dp(6), ed.dp(8), ed.dp(6))
            fun commit() {
                val nn = text.toString().trim()
                if (nn.isNotEmpty() && nn != Native.str(Native.getName(d.id))) {
                    ed.snap(); Native.setName(d.id, Native.bytes(nn)); ed.markDirty(); ed.refreshHierarchy()
                }
            }
            setOnEditorActionListener { v, _, _ -> commit(); v.hideKeyboard(); v.clearFocus(); true }
            setOnFocusChangeListener { _, has -> if (!has) commit() }
        }
        nameField = et
        row.addView(et, LinearLayout.LayoutParams(0, -2, 1f))
        body.addView(row, LinearLayout.LayoutParams(-1, -2))

        val tagRow = LinearLayout(ed).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        tagRow.addView(ed.tv(L.t(ed, "tag"), 11f, C.MUTED), LinearLayout.LayoutParams(ed.dp(44), -2))
        val tag = EditText(ed).apply {
            setText(d.tag); setTextColor(C.TEXT); textSize = 12f; setSingleLine(true)
            imeOptions = EditorInfo.IME_ACTION_DONE
            background = ed.rounded(C.PANEL2, 8); setPadding(ed.dp(8), ed.dp(5), ed.dp(8), ed.dp(5))
            fun commit() {
                val t = text.toString().trim()
                if (t != d.tag && t.isNotEmpty()) { ed.snap(); Native.setTag(d.id, Native.bytes(t)); ed.markDirty() }
            }
            setOnEditorActionListener { v, _, _ -> commit(); v.hideKeyboard(); v.clearFocus(); true }
            setOnFocusChangeListener { _, has -> if (!has) commit() }
        }
        tagRow.addView(tag, LinearLayout.LayoutParams(0, -2, 1f))
        body.addView(tagRow, LinearLayout.LayoutParams(-1, -2).apply { topMargin = ed.dp(4) })

        val parentRow = LinearLayout(ed).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        parentRow.addView(ed.tv(L.t(ed, "parent"), 11f, C.MUTED), LinearLayout.LayoutParams(ed.dp(44), -2))
        parentRow.addView(ed.btn(if (d.parent == 0) L.t(ed, "root") else d.parentName, false, 12f, 8, 4) { ed.showParentPicker(d.id) },
            LinearLayout.LayoutParams(0, -2, 1f))
        body.addView(parentRow, LinearLayout.LayoutParams(-1, -2).apply { topMargin = ed.dp(4) })
    }

    private fun component(c: CompBlock) {
        val card = LinearLayout(ed).apply {
            orientation = LinearLayout.VERTICAL
            background = ed.rounded(C.PANEL2, 10)
            setPadding(ed.dp(8), ed.dp(6), ed.dp(8), ed.dp(8))
        }
        val head = LinearLayout(ed).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        val tt = L.t(ed, "c_${c.name}")
        head.addView(ed.tv(if (tt == "c_${c.name}") c.name else tt, 12f, C.ORANGE, true), LinearLayout.LayoutParams(0, -2, 1f))
        if (c.removable) head.addView(ed.btn("✕", false, 11f, 8, 2) {
            ed.snap(); Native.removeComponent(objId, Native.bytes(c.name)); ed.markDirty(); ed.refreshHierarchy(); rebuild()
        })
        card.addView(head)
        for (p in c.props) prop(card, c.index, p)
        if (c.name == "Animator") animatorTools(card)
        body.addView(card, LinearLayout.LayoutParams(-1, -2).apply { topMargin = ed.dp(8) })
    }

    private fun commit(ci: Int, key: String, v: String, structural: Boolean = false) {
        if (objId < 0 && ci >= 0) return
        ed.snap()
        if (setValue(ci, key, v)) {
            ed.markDirty()
            if (structural) ed.refreshHierarchy()
            refreshValues()
        }
    }

    private fun numField(): EditText = EditText(ed).apply {
        setTextColor(C.TEXT); textSize = 12f; setSingleLine(true); setSelectAllOnFocus(true)
        inputType = InputType.TYPE_CLASS_NUMBER or InputType.TYPE_NUMBER_FLAG_DECIMAL or InputType.TYPE_NUMBER_FLAG_SIGNED
        imeOptions = EditorInfo.IME_ACTION_DONE
        background = ed.rounded(C.PANEL, 6); setPadding(ed.dp(5), ed.dp(6), ed.dp(5), ed.dp(6))
    }

    private fun prop(card: LinearLayout, ci: Int, p: PropLine) {
        val key = "$ci:${p.key}"
        val lbl = label(p.key)
        when (p.kind) {
            'v' -> {
                card.addView(ed.tv(lbl, 11f, C.MUTED).apply { setPadding(0, ed.dp(5), 0, 0) })
                val fields = Array(3) { numField() }
                val cols = intArrayOf(0xFFFF6060.toInt(), 0xFF60E060.toInt(), 0xFF6090FF.toInt())
                val row = LinearLayout(ed).apply { orientation = LinearLayout.HORIZONTAL }
                val parts = p.value.split(',')
                for (i in 0..2) {
                    fields[i].setText(fmt(parts.getOrNull(i)?.toFloatOrNull() ?: 0f))
                    val cell = LinearLayout(ed).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
                    cell.addView(ed.tv("XYZ"[i].toString(), 10f, cols[i], true).apply { setPadding(ed.dp(2), 0, ed.dp(2), 0) })
                    cell.addView(fields[i], LinearLayout.LayoutParams(0, -2, 1f))
                    row.addView(cell, LinearLayout.LayoutParams(0, -2, 1f).apply { marginEnd = ed.dp(3) })
                }
                var shown = p.value
                fun send() {
                    val cur = shown.split(',')
                    val vals = (0..2).map { parseNum(fields[it].text.toString(), cur.getOrNull(it)?.toFloatOrNull() ?: 0f) }
                    val text = vals.joinToString(",") { String.format(java.util.Locale.US, "%.6g", it) }
                    if (text != shown) commit(ci, p.key, text, structural = ci == 0)
                }
                for (f in fields) {
                    f.setOnEditorActionListener { v, _, _ -> send(); v.hideKeyboard(); v.clearFocus(); true }
                    f.setOnFocusChangeListener { _, has -> if (!has) send() }
                }
                updaters[key] = { v ->
                    shown = v
                    val ps = v.split(',')
                    for (i in 0..2) if (!fields[i].hasFocus()) fields[i].setText(fmt(ps.getOrNull(i)?.toFloatOrNull() ?: 0f))
                }
                card.addView(row)
            }
            'f' -> {
                card.addView(ed.tv(lbl, 11f, C.MUTED).apply { setPadding(0, ed.dp(5), 0, 0) })
                val unit = p.min >= 0f && p.max <= 1.0001f
                if (unit) {
                    val valueView = ed.tv(fmt(p.value.toFloatOrNull() ?: 0f), 11f, C.TEXT)
                    val sb = SeekBar(ed).apply {
                        max = 1000
                        progress = (((p.value.toFloatOrNull() ?: 0f) - p.min) / (p.max - p.min) * 1000f).toInt().coerceIn(0, 1000)
                        progressTintList = ColorStateList.valueOf(C.ORANGE)
                        thumbTintList = ColorStateList.valueOf(C.ORANGE)
                        setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                            override fun onProgressChanged(s: SeekBar?, v: Int, fromUser: Boolean) {
                                if (!fromUser) return
                                val value = p.min + (p.max - p.min) * v / 1000f
                                valueView.text = fmt(value)
                                if (setValue(ci, p.key, value.toString())) ed.markDirty()
                            }
                            override fun onStartTrackingTouch(s: SeekBar?) { ed.snap() }
                            override fun onStopTrackingTouch(s: SeekBar?) { ed.markDirty() }
                        })
                    }
                    val row = LinearLayout(ed).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
                    row.addView(sb, LinearLayout.LayoutParams(0, -2, 1f))
                    row.addView(valueView, LinearLayout.LayoutParams(ed.dp(36), -2))
                    updaters[key] = { v ->
                        val x = v.toFloatOrNull() ?: 0f
                        valueView.text = fmt(x)
                        if (!sb.isPressed) sb.progress = ((x - p.min) / (p.max - p.min) * 1000f).toInt().coerceIn(0, 1000)
                    }
                    card.addView(row)
                } else {
                    val f = numField().apply { setText(fmt(p.value.toFloatOrNull() ?: 0f)) }
                    var shown = p.value
                    fun send() {
                        val x = parseNum(f.text.toString(), shown.toFloatOrNull() ?: 0f)
                        val text = String.format(java.util.Locale.US, "%.6g", x)
                        if (text != shown) commit(ci, p.key, text)
                    }
                    f.setOnEditorActionListener { v, _, _ -> send(); v.hideKeyboard(); v.clearFocus(); true }
                    f.setOnFocusChangeListener { _, has -> if (!has) send() }
                    updaters[key] = { v -> shown = v; if (!f.hasFocus()) f.setText(fmt(v.toFloatOrNull() ?: 0f)) }
                    card.addView(f, LinearLayout.LayoutParams(-1, -2))
                }
            }
            'b' -> {
                val cb = CheckBox(ed).apply {
                    text = lbl; setTextColor(C.TEXT); textSize = 12f
                    isChecked = p.value == "1"
                    buttonTintList = ColorStateList.valueOf(C.ORANGE)
                    setOnCheckedChangeListener { b, on -> if (b.isPressed) commit(ci, p.key, if (on) "1" else "0", structural = true) }
                }
                updaters[key] = { v -> val on = v == "1"; if (cb.isChecked != on) cb.isChecked = on }
                card.addView(cb)
            }
            'e' -> {
                val opts = p.extra.split(',')
                card.addView(ed.tv(lbl, 11f, C.MUTED).apply { setPadding(0, ed.dp(5), 0, 0) })
                val b = ed.btn("", false, 12f, 8, 5) {}
                fun setLabel(v: String) { b.text = optionLabel(opts.getOrElse(v.toIntOrNull() ?: 0) { "?" }) + "  ▾" }
                setLabel(p.value)
                b.setOnClickListener {
                    ed.showDialog(ed.dialogBuilder().setTitle(lbl).setItems(opts.map { optionLabel(it) }.toTypedArray()) { _, i ->
                        commit(ci, p.key, i.toString(), structural = true)
                    })
                }
                updaters[key] = { v -> setLabel(v) }
                card.addView(b, LinearLayout.LayoutParams(-1, -2))
            }
            'c' -> {
                card.addView(ed.tv(lbl, 11f, C.MUTED).apply { setPadding(0, ed.dp(5), 0, 0) })
                var cur = p.value.split(',').map { it.toFloatOrNull() ?: 0f }
                val preview = View(ed)
                fun paint() { preview.background = ed.rounded(rgb(cur), 8, C.TEXT, 1) }
                paint()
                preview.setOnClickListener { showColorDialog(lbl, cur) { c -> commit(ci, p.key, c.joinToString(",") { String.format(java.util.Locale.US, "%.4f", it) }) } }
                val sw = LinearLayout(ed).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
                sw.addView(preview, LinearLayout.LayoutParams(ed.dp(34), ed.dp(30)).apply { marginEnd = ed.dp(8) })
                for (c in PALETTE) {
                    val v = View(ed).apply {
                        background = ed.rounded(rgb(c.toList()), 8, C.TEXT, 1)
                        setOnClickListener { commit(ci, p.key, c.joinToString(",")) }
                    }
                    sw.addView(v, LinearLayout.LayoutParams(ed.dp(26), ed.dp(26)).apply { marginEnd = ed.dp(5) })
                }
                updaters[key] = { v -> cur = v.split(',').map { it.toFloatOrNull() ?: 0f }; paint() }
                card.addView(HorizontalScrollView(ed).apply { isHorizontalScrollBarEnabled = false; addView(sw) })
            }
            's' -> {
                card.addView(ed.tv(lbl, 11f, C.MUTED).apply { setPadding(0, ed.dp(5), 0, 0) })
                if (p.extra != "rw") {
                    val t = ed.tv(p.value, 12f, C.TEXT).apply { background = ed.rounded(C.PANEL, 6); setPadding(ed.dp(6), ed.dp(5), ed.dp(6), ed.dp(5)); maxLines = 2 }
                    updaters[key] = { v -> t.text = v }
                    card.addView(t)
                } else {
                    val et = EditText(ed).apply {
                        setText(p.value); setTextColor(C.TEXT); textSize = 12f; setSingleLine(true)
                        imeOptions = EditorInfo.IME_ACTION_DONE
                        background = ed.rounded(C.PANEL, 6); setPadding(ed.dp(6), ed.dp(6), ed.dp(6), ed.dp(6))
                    }
                    var shown = p.value
                    fun send() { val t = et.text.toString().trim(); if (t != shown) commit(ci, p.key, t) }
                    et.setOnEditorActionListener { v, _, _ -> send(); v.hideKeyboard(); v.clearFocus(); true }
                    et.setOnFocusChangeListener { _, has -> if (!has) send() }
                    updaters[key] = { v -> shown = v; if (!et.hasFocus()) et.setText(v) }
                    val row = LinearLayout(ed).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
                    row.addView(et, LinearLayout.LayoutParams(0, -2, 1f))
                    if (p.key == "clip" || p.key == "file") row.addView(ed.btn("…", false, 12f, 10, 4) { pickAsset(p.key == "file") { name -> et.setText(name); commit(ci, p.key, name) } },
                        LinearLayout.LayoutParams(-2, -2).apply { marginStart = ed.dp(4) })
                    card.addView(row)
                }
            }
        }
    }

    private fun rgb(c: List<Float>) = Color.rgb(((c.getOrElse(0) { 0f }) * 255).toInt().coerceIn(0, 255),
        ((c.getOrElse(1) { 0f }) * 255).toInt().coerceIn(0, 255), ((c.getOrElse(2) { 0f }) * 255).toInt().coerceIn(0, 255))

    private fun showColorDialog(title: String, start: List<Float>, onDone: (List<Float>) -> Unit) {
        val vals = FloatArray(3) { start.getOrElse(it) { 0f } }
        val col = LinearLayout(ed).apply { orientation = LinearLayout.VERTICAL; setPadding(ed.dp(20), ed.dp(8), ed.dp(20), 0) }
        val prev = View(ed).apply { background = ed.rounded(rgb(vals.toList()), 8, C.TEXT, 1) }
        col.addView(prev, LinearLayout.LayoutParams(-1, ed.dp(36)))
        for (i in 0..2) {
            col.addView(ed.tv("RGB"[i].toString(), 12f, intArrayOf(0xFFFF6060.toInt(), 0xFF60E060.toInt(), 0xFF6090FF.toInt())[i], true))
            col.addView(SeekBar(ed).apply {
                max = 255; progress = (vals[i] * 255).toInt()
                setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                    override fun onProgressChanged(s: SeekBar?, v: Int, fromUser: Boolean) {
                        vals[i] = v / 255f; prev.background = ed.rounded(rgb(vals.toList()), 8, C.TEXT, 1)
                    }
                    override fun onStartTrackingTouch(s: SeekBar?) {}
                    override fun onStopTrackingTouch(s: SeekBar?) {}
                })
            })
        }
        ed.showDialog(ed.dialogBuilder().setTitle(title).setView(col)
            .setPositiveButton(L.t(ed, "ok")) { _, _ -> onDone(vals.toList()) }
            .setNegativeButton(L.t(ed, "cancel"), null))
    }

    /** Keyframe recording: "+ Key at sec" stores the object's current transform at that time. */
    private fun animatorTools(card: LinearLayout) {
        val row = LinearLayout(ed).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        val t = numField().apply { setText("0") }
        row.addView(t, LinearLayout.LayoutParams(ed.dp(54), -2))
        row.addView(ed.btn(L.t(ed, "add_key"), true, 11f, 8, 4) {
            val sec = parseNum(t.text.toString(), 0f)
            ed.snap()
            if (Native.animAddKey(objId, sec)) { ed.markDirty(); ed.toast(L.t(ed, "key_added")); refreshValues(); t.setText(fmt(sec + 1f)) }
        }, LinearLayout.LayoutParams(0, -2, 1f).apply { marginStart = ed.dp(4) })
        row.addView(ed.btn(L.t(ed, "clear_keys"), false, 11f, 8, 4) {
            ed.snap(); Native.animClear(objId); ed.markDirty(); refreshValues()
        }, LinearLayout.LayoutParams(-2, -2).apply { marginStart = ed.dp(4) })
        card.addView(row, LinearLayout.LayoutParams(-1, -2).apply { topMargin = ed.dp(8) })
    }

    private fun pickAsset(scripts: Boolean, onPick: (String) -> Unit) {
        val exts = if (scripts) listOf("lua") else listOf("wav", "ogg", "mp3")
        val files = ProjectStore.assetsDir(ed.dir).listFiles()?.filter { it.extension.lowercase() in exts }?.map { it.name }?.sorted() ?: emptyList()
        if (files.isEmpty()) { ed.toast(L.t(ed, if (scripts) "no_scripts" else "no_audio")); return }
        ed.showDialog(ed.dialogBuilder().setTitle(L.t(ed, if (scripts) "edit_script" else "pick_clip")).setItems(files.toTypedArray()) { _, i -> onPick(files[i]) })
    }

    private fun showAddComponent() {
        if (objId < 0) return
        val types = listOf("MeshRenderer", "Light", "BoxCollider", "Rigidbody", "Animator", "AudioSource", "Script", "NavAgent", "PlayerController")
        val labels = types.map { val t = L.t(ed, "c_$it"); if (t == "c_$it") it else t }
        ed.showDialog(ed.dialogBuilder().setTitle(L.t(ed, "add_component")).setItems(labels.toTypedArray()) { _, i ->
            ed.snap()
            if (Native.addComponent(objId, Native.bytes(types[i]))) { ed.markDirty(); ed.refreshHierarchy(); rebuild() }
            else ed.toast(L.t(ed, "comp_exists"))
        })
    }

    companion object {
        val PALETTE = listOf(
            floatArrayOf(1f, 0.45f, 0.1f), floatArrayOf(0.9f, 0.15f, 0.15f), floatArrayOf(0.2f, 0.7f, 0.25f),
            floatArrayOf(0.15f, 0.4f, 0.95f), floatArrayOf(0.95f, 0.85f, 0.2f), floatArrayOf(0.95f, 0.95f, 0.95f),
            floatArrayOf(0.6f, 0.6f, 0.62f), floatArrayOf(0.2f, 0.2f, 0.22f), floatArrayOf(0.45f, 0.3f, 0.18f),
            floatArrayOf(0.6f, 0.25f, 0.8f))
    }
}
