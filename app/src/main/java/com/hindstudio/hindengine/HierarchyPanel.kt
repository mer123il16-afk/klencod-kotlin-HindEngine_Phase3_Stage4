package com.hindstudio.hindengine

import android.view.Gravity
import android.view.View
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView

/** One row of the engine's hierarchy listing (see Engine::tree()). */
class HRow(val id: Int, val depth: Int, val parent: Int, val active: Boolean, val kind: Int, val hasChildren: Boolean, val name: String)

fun parseTree(): List<HRow> {
    val out = ArrayList<HRow>()
    for (ln in Native.str(Native.getTree()).split('\n')) {
        if (ln.isBlank()) continue
        val f = ln.split('\t', limit = 7)
        if (f.size < 7) continue
        out.add(HRow(f[0].toIntOrNull() ?: continue, f[1].toIntOrNull() ?: 0, f[2].toIntOrNull() ?: 0, f[3] == "1",
            f[4].toIntOrNull() ?: 0, f[5] == "1", f[6]))
    }
    return out
}

/** Left panel: scene tree with expand/collapse, selection and a context menu per object. */
class HierarchyPanel(private val ed: EditorActivity) {
    val view = LinearLayout(ed).apply { orientation = LinearLayout.VERTICAL; setBackgroundColor(C.PANEL) }
    private val list = LinearLayout(ed).apply { orientation = LinearLayout.VERTICAL }
    private val title = ed.tv(L.t(ed, "hierarchy"), 12f, C.MUTED, true)
    private val collapsed = HashSet<Int>()

    init {
        val head = LinearLayout(ed).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL; setPadding(ed.dp(8), ed.dp(4), ed.dp(4), ed.dp(4)) }
        head.addView(title, LinearLayout.LayoutParams(0, -2, 1f))
        head.addView(ed.btn("+", true, 14f, 10, 2) { showCreateMenu(0) })
        view.addView(head, LinearLayout.LayoutParams(-1, -2))
        view.addView(ScrollView(ed).apply { addView(list); isVerticalScrollBarEnabled = true }, LinearLayout.LayoutParams(-1, 0, 1f))
    }

    private fun icon(kind: Int): Pair<String, Int> = when (kind) {
        1 -> "■" to 0xFF9AB4FF.toInt()
        2 -> "▲" to 0xFF7FE0A0.toInt()
        3 -> "●" to 0xFFFFD060.toInt()
        4 -> "◆" to 0xFFFFB040.toInt()
        5 -> "★" to 0xFFFFE070.toInt()
        6 -> "♦" to 0xFFFF7A00.toInt()
        else -> "○" to C.MUTED
    }

    fun refresh() {
        list.removeAllViews()
        val rows = parseTree()
        title.text = "${L.t(ed, "hierarchy")} (${rows.size})"
        val sel = Native.getSelected()
        var skipBelow = -1
        for (r in rows) {
            if (skipBelow >= 0 && r.depth > skipBelow) continue
            skipBelow = -1
            if (collapsed.contains(r.id) && r.hasChildren) skipBelow = r.depth
            list.addView(rowView(r, sel))
        }
    }

    private fun rowView(r: HRow, sel: Int): View {
        val row = LinearLayout(ed).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            background = ed.rounded(if (r.id == sel) 0x88FF7A00.toInt() else 0x00000000, 6)
            setPadding(ed.dp(4 + 12 * r.depth.coerceAtMost(8)), ed.dp(5), ed.dp(4), ed.dp(5))
            setOnClickListener { Native.select(r.id); ed.onSelectionChangedFromUi() }
            setOnLongClickListener { Native.select(r.id); ed.onSelectionChangedFromUi(); showObjectMenu(r); true }
        }
        val arrow = ed.tv(if (!r.hasChildren) " " else if (collapsed.contains(r.id)) "▸" else "▾", 13f, C.MUTED).apply {
            gravity = Gravity.CENTER
            if (r.hasChildren) setOnClickListener {
                if (!collapsed.add(r.id)) collapsed.remove(r.id)
                refresh()
            }
        }
        row.addView(arrow, LinearLayout.LayoutParams(ed.dp(20), -2))
        val (g, col) = icon(r.kind)
        row.addView(ed.tv(g, 12f, if (r.active) col else C.MUTED).apply { setPadding(0, 0, ed.dp(5), 0) })
        row.addView(ed.tv(r.name, 13f, if (r.active) C.TEXT else C.MUTED, r.id == sel).apply {
            maxLines = 1
            ellipsize = android.text.TextUtils.TruncateAt.END
            if (!r.active) paintFlags = paintFlags or android.graphics.Paint.STRIKE_THRU_TEXT_FLAG
        }, LinearLayout.LayoutParams(0, -2, 1f))
        return row
    }

    /** "+" menu: new GameObjects. [parent] = 0 creates at the scene root. */
    fun showCreateMenu(parent: Int) {
        val keys = listOf("create_empty", "cube", "sphere", "plane", "cylinder", "cone", "point_light", "spot_light", "sun", "player_start")
        val types = listOf(9, 0, 1, 2, 3, 4, 6, 7, 8, 9)
        val labels = keys.map { L.t(ed, it) }
        ed.showDialog(ed.dialogBuilder().setTitle(L.t(ed, "create")).setItems(labels.toTypedArray()) { _, i ->
            ed.snap()
            val id = Native.add(types[i], Native.bytes("${labels[i]} ${Native.count() + 1}"))
            if (keys[i] == "player_start") Native.addComponent(id, Native.bytes("PlayerController"))
            if (parent != 0) Native.setParent(id, parent)
            ed.markDirty(); ed.refreshAll()
        })
    }

    private fun showObjectMenu(r: HRow) {
        val acts = ArrayList<Pair<String, () -> Unit>>()
        acts.add(L.t(ed, "rename") to {
            ed.askText(L.t(ed, "name"), r.name) { n ->
                if (n.isNotEmpty()) { ed.snap(); Native.setName(r.id, Native.bytes(n)); ed.markDirty(); ed.refreshAll() }
            }
        })
        acts.add(L.t(ed, "focus") to { Native.focusSelected() })
        acts.add(L.t(ed, "create_child") to { showCreateMenu(r.id) })
        acts.add(L.t(ed, "dup") to { ed.snap(); Native.duplicateSelected(); ed.markDirty(); ed.refreshAll() })
        acts.add(L.t(ed, "set_parent") to { ed.showParentPicker(r.id) })
        if (r.parent != 0) acts.add(L.t(ed, "unparent") to {
            ed.snap(); Native.setParent(r.id, 0); ed.markDirty(); ed.refreshAll()
        })
        acts.add(L.t(ed, "save_prefab") to { ed.saveSelectedAsPrefab() })
        acts.add(L.t(ed, "del") to {
            val ask = if (r.hasChildren) L.t(ed, "confirm_delete_obj") else L.t(ed, "confirm_delete") + "\n" + r.name
            ed.showDialog(ed.dialogBuilder().setMessage(ask)
                .setPositiveButton(L.t(ed, "delete")) { _, _ -> ed.snap(); Native.removeSelected(); ed.markDirty(); ed.refreshAll() }
                .setNegativeButton(L.t(ed, "cancel"), null))
        })
        ed.showDialog(ed.dialogBuilder().setTitle(r.name).setItems(acts.map { it.first }.toTypedArray()) { _, i -> acts[i].second() })
    }
}
