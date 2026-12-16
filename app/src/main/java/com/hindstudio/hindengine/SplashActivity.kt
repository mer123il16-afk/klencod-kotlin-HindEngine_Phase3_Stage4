package com.hindstudio.hindengine

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.widget.LinearLayout
import android.widget.ProgressBar

class SplashActivity : Activity() {
    override fun onCreate(b: Bundle?) {
        super.onCreate(b)
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setBackgroundColor(C.BG)
            layoutDirection = L.dir(this@SplashActivity)
            padForCutout(dp(24))
        }
        goImmersive()
        root.addView(tv("HIND ENGINE", 32f, C.ORANGE, true).apply { gravity = Gravity.CENTER })
        root.addView(tv("HIND GAME STUDIO", 16f, C.TEXT, true).apply { gravity = Gravity.CENTER; setPadding(0, dp(4), 0, dp(12)) })
        root.addView(ProgressBar(this).apply {
            indeterminateTintList = android.content.res.ColorStateList.valueOf(C.ORANGE)
        }, LinearLayout.LayoutParams(dp(36), dp(36)))
        root.addView(tv(L.t(this, "version"), 12f, C.MUTED).apply { gravity = Gravity.CENTER; setPadding(0, dp(14), 0, 0) })
        root.addView(tv("© " + L.t(this, "created_by"), 12f, C.MUTED).apply { gravity = Gravity.CENTER; setPadding(0, dp(4), 0, 0) })
        setContentView(root)
        Handler(Looper.getMainLooper()).postDelayed({
            startActivity(Intent(this, ProjectsActivity::class.java))
            finish()
        }, 1600)
    }
}
