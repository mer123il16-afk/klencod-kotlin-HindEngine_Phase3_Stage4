package com.hindstudio.hindengine

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.view.Gravity
import android.view.View
import android.widget.LinearLayout
import android.widget.ScrollView
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

class ProjectsActivity : Activity() {
    private lateinit var list: LinearLayout

    override fun onCreate(b: Bundle?) {
        super.onCreate(b)
        build()
    }

    override fun onResume() { super.onResume(); refresh() }

    private fun build() {
        goImmersive()
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setBackgroundColor(C.BG)
            layoutDirection = L.dir(this@ProjectsActivity)
            padForCutout(dp(16))
        }
        // left column: brand + actions
        val side = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; gravity = Gravity.CENTER_VERTICAL }
        side.addView(tv("HIND ENGINE", 26f, C.ORANGE, true))
        side.addView(tv("HIND GAME STUDIO", 12f, C.MUTED, true))
        side.addView(tv(L.t(this, "projects"), 14f, C.MUTED).apply { setPadding(0, dp(10), 0, 0) })
        side.addView(btn(L.t(this, "new_project"), accent = true, sp = 15f) {
            askText(L.t(this, "project_name"), "My Game") { n ->
                val p = ProjectStore.create(this, n)
                if (p != null) open(p) else refresh()
            }
        }, LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(14) })
        side.addView(btn(L.t(this, "lang_btn")) {
            L.setAr(this, !L.ar(this)); recreate()
        }, LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(8) })
        side.addView(tv(L.t(this, "version"), 10f, C.MUTED).apply { setPadding(0, dp(14), 0, 0) })
        side.addView(tv("© " + L.t(this, "created_by"), 10f, C.MUTED))
        root.addView(side, LinearLayout.LayoutParams(dp(230), -1).apply { marginEnd = dp(16); marginStart = dp(16) })
        list = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        root.addView(ScrollView(this).apply { addView(list) }, LinearLayout.LayoutParams(0, -1, 1f))
        setContentView(root)
    }

    private fun open(p: File) {
        startActivity(Intent(this, EditorActivity::class.java).putExtra("project", p.absolutePath))
    }

    private fun refresh() {
        list.removeAllViews()
        val ps = ProjectStore.list(this)
        if (ps.isEmpty()) {
            list.addView(tv(L.t(this, "no_projects"), 14f, C.MUTED).apply { setPadding(0, dp(30), 0, 0); gravity = Gravity.CENTER })
            return
        }
        val df = SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.US)
        for (p in ps) {
            val row = LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                background = rounded(C.PANEL, 12)
                setPadding(dp(14), dp(12), dp(10), dp(12))
            }
            val info = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
            info.addView(tv(p.name, 16f, C.TEXT, true))
            info.addView(tv(df.format(Date(ProjectStore.lastActivity(p))), 11f, C.MUTED))
            row.addView(info, LinearLayout.LayoutParams(0, -2, 1f))
            row.addView(btn(L.t(this, "open"), true) { open(p) })
            row.addView(btn(L.t(this, "delete")) {
                showDialog(dialogBuilder().setMessage(L.t(this, "confirm_delete") + "\n" + p.name)
                    .setPositiveButton(L.t(this, "delete")) { _, _ -> ProjectStore.delete(p); refresh() }
                    .setNegativeButton(L.t(this, "cancel"), null))
            }, LinearLayout.LayoutParams(-2, -2).apply { marginStart = dp(6) })
            list.addView(row, LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = dp(8) })
        }
    }
}
