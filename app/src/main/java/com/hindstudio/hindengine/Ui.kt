package com.hindstudio.hindengine

import android.app.Activity
import android.app.AlertDialog
import android.content.Context
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.StateListDrawable
import android.os.Build
import android.view.WindowManager
import android.text.InputType
import android.view.Gravity
import android.view.View
import android.view.inputmethod.InputMethodManager
import android.widget.Button
import android.widget.EditText
import android.widget.TextView

object C {
    val BG = 0xFF0E0E10.toInt()
    val PANEL = 0xFF1A1B1E.toInt()
    val PANEL2 = 0xFF2A2B30.toInt()
    val ORANGE = 0xFFFF7A00.toInt()
    val ORANGE_D = 0xFFC85F00.toInt()
    val TEXT = 0xFFFFFFFF.toInt()
    val MUTED = 0xFF9A9CA3.toInt()
    val TOP = 0xCC0E0E10.toInt()
}

/** Arabic / English strings. */
object L {
    private const val P = "hind"
    fun ar(c: Context) = c.getSharedPreferences(P, 0).getString("lang", "ar") == "ar"
    fun setAr(c: Context, ar: Boolean) { c.getSharedPreferences(P, 0).edit().putString("lang", if (ar) "ar" else "en").apply() }
    fun t(c: Context, k: String): String { val e = S[k] ?: return k; return if (ar(c)) e.first else e.second }
    fun dir(c: Context) = if (ar(c)) View.LAYOUT_DIRECTION_RTL else View.LAYOUT_DIRECTION_LTR

    private val S: Map<String, Pair<String, String>> = mapOf(
        "projects" to ("المشاريع" to "Projects"),
        "new_project" to ("+ مشروع جديد" to "+ New project"),
        "open" to ("فتح" to "Open"), "delete" to ("حذف" to "Delete"),
        "cancel" to ("إلغاء" to "Cancel"), "ok" to ("موافق" to "OK"), "save" to ("حفظ" to "Save"),
        "project_name" to ("اسم المشروع" to "Project name"),
        "no_projects" to ("لا توجد مشاريع بعد. أنشئ مشروعك الأول." to "No projects yet. Create your first one."),
        "confirm_delete" to ("حذف نهائي؟" to "Delete permanently?"),
        "lang_btn" to ("English" to "العربية"),
        "back" to ("رجوع" to "Back"), "undo" to ("تراجع" to "Undo"), "redo" to ("إعادة" to "Redo"),
        "play" to ("تشغيل" to "Play"), "stop" to ("إيقاف" to "Stop"),
        "t_select" to ("تحديد" to "Select"), "t_move" to ("تحريك" to "Move"),
        "t_rotate" to ("تدوير" to "Rotate"), "t_scale" to ("تكبير" to "Scale"),
        "axis_free" to ("حر" to "Free"),
        "add" to ("إضافة" to "Add"), "del" to ("حذف" to "Delete"), "dup" to ("نسخ" to "Duplicate"),
        "cube" to ("مكعب" to "Cube"), "sphere" to ("كرة" to "Sphere"), "plane" to ("أرضية" to "Plane"),
        "cylinder" to ("أسطوانة" to "Cylinder"), "cone" to ("مخروط" to "Cone"),
        "tab_h" to ("العناصر" to "Hierarchy"), "tab_i" to ("الخصائص" to "Inspector"),
        "tab_s" to ("المشاهد" to "Scenes"), "tab_a" to ("الأصول" to "Assets"), "tab_set" to ("الإعدادات" to "Settings"),
        "nothing" to ("لا يوجد عنصر محدد" to "Nothing selected"),
        "name" to ("الاسم" to "Name"), "position" to ("الموضع" to "Position"),
        "rotation" to ("الدوران" to "Rotation"), "scale" to ("الحجم" to "Scale"),
        "color" to ("اللون" to "Color"), "metallic" to ("المعدنية" to "Metallic"), "roughness" to ("الخشونة" to "Roughness"),
        "new_scene" to ("+ مشهد جديد" to "+ New scene"), "scene_name" to ("اسم المشهد" to "Scene name"),
        "current" to ("(الحالي)" to "(current)"),
        "import_asset" to ("+ استيراد ملف" to "+ Import file"),
        "assets_note" to ("استورد ملفات GLB (يُفضّل) ثم أضفها للمشهد. ملف glTF يحتاج استيراد ملفاته المرتبطة أيضاً." to
                "Import GLB files (recommended), then add them to the scene. A glTF also needs its linked files imported."),
        "point_light" to ("ضوء نقطي" to "Point light"), "spot_light" to ("ضوء كشاف" to "Spot light"),
        "sun" to ("الشمس (ضوء اتجاهي)" to "Sun (directional)"), "model" to ("موديل" to "Model"),
        "intensity" to ("الشدة" to "Intensity"), "range" to ("المدى" to "Range"), "angle" to ("الزاوية" to "Angle"),
        "shadows" to ("الظلال" to "Shadows"),
        "adding_model" to ("جارٍ تحميل الموديل..." to "Loading model..."),
        "model_err" to ("تعذّر تحميل الموديل" to "Couldn't load the model"),
        "add_to_scene" to ("إضافة للمشهد" to "Add to scene"),
        "no_assets" to ("لا توجد أصول" to "No assets"),
        "quality" to ("الجودة" to "Quality"), "low" to ("منخفضة" to "Low"), "med" to ("متوسطة" to "Medium"), "high" to ("عالية" to "High"),
        "fps_cap" to ("حد الإطارات" to "FPS limit"), "grid" to ("الشبكة" to "Grid"), "fog" to ("الضباب" to "Fog"),
        "stats" to ("عرض FPS والذاكرة" to "Show FPS / memory"), "language" to ("اللغة" to "Language"),
        "on" to ("تشغيل" to "On"), "off" to ("إيقاف" to "Off"),
        "saved" to ("تم الحفظ" to "Saved"),
        "no_es3" to ("جهازك لا يدعم OpenGL ES 3.0، لا يمكن تشغيل المحرر." to "Your device doesn't support OpenGL ES 3.0; the editor can't run."),
        "gl_error" to ("خطأ في الرسوميات" to "Graphics error"),
        "play_hint" to ("اللمس يسار: حركة • يمين: نظر" to "Left touch: move • Right: look"),
        "jump" to ("قفز" to "Jump"),
        "load_fail" to ("تعذّر فتح المشهد" to "Couldn't open the scene"),
        "import_fail" to ("فشل الاستيراد" to "Import failed"), "imported" to ("تم الاستيراد" to "Imported"),
        "created_by" to ("تطوير Mohanad Al-Aidi" to "Developed by Mohanad Al-Aidi"),
        "version" to ("الإصدار 0.3 – المرحلة 3 / الجزء 1" to "Version 0.3 – Phase 3 / Stage 1"),
        // ---- phase 3 stage 1: editor workspace
        "tab_c" to ("السجل" to "Console"),
        "hierarchy" to ("التسلسل الهرمي" to "Hierarchy"), "inspector" to ("المفتش" to "Inspector"),
        "create" to ("إنشاء" to "Create"), "create_empty" to ("كائن فارغ" to "Empty GameObject"),
        "player_start" to ("نقطة بداية اللاعب" to "Player start"),
        "create_child" to ("إنشاء كائن ابن" to "Create child"), "rename" to ("إعادة تسمية" to "Rename"),
        "set_parent" to ("تعيين الأب…" to "Set parent…"), "unparent" to ("إلغاء الأب (نقل للجذر)" to "Unparent (move to root)"),
        "root" to ("(الجذر)" to "(root)"), "parent" to ("الأب" to "Parent"), "tag" to ("الوسم" to "Tag"),
        "active" to ("فعّال" to "Active"), "focus" to ("تركيز" to "Focus"),
        "save_prefab" to ("حفظ كـ Prefab" to "Save as Prefab"), "prefab_name" to ("اسم الـ Prefab" to "Prefab name"),
        "prefab_saved" to ("تم حفظ الـ Prefab" to "Prefab saved"), "prefab_fail" to ("تعذّر إنشاء الـ Prefab" to "Couldn't create the prefab"),
        "instantiate" to ("إنشاء" to "Instantiate"),
        "add_component" to ("+ إضافة مكوّن" to "+ Add component"), "remove" to ("إزالة" to "Remove"),
        "comp_exists" to ("المكوّن موجود أو غير مسموح" to "Component already present or not allowed"),
        "confirm_delete_obj" to ("حذف العنصر وكل أبنائه؟" to "Delete this object and all its children?"),
        "no_children_parent" to ("لا يمكن جعل العنصر أباً لنفسه أو لأحد أبنائه" to "An object can't be parented to itself or its children"),
        "c_Transform" to ("التحويل (Transform)" to "Transform"), "c_MeshRenderer" to ("عارض المجسم (MeshRenderer)" to "Mesh Renderer"),
        "c_ModelRenderer" to ("عارض الموديل (ModelRenderer)" to "Model Renderer"), "c_Light" to ("الضوء (Light)" to "Light"),
        "c_BoxCollider" to ("مصادم صندوقي (BoxCollider)" to "Box Collider"),
        "c_PlayerController" to ("متحكم اللاعب (PlayerController)" to "Player Controller"),
        "p_pos" to ("الموضع" to "Position"), "p_rot" to ("الدوران" to "Rotation"), "p_scl" to ("الحجم" to "Scale"),
        "p_mesh" to ("المجسم" to "Mesh"), "p_color" to ("اللون" to "Color"), "p_metallic" to ("المعدنية" to "Metallic"),
        "p_roughness" to ("الخشونة" to "Roughness"), "p_castShadow" to ("يلقي ظلاً" to "Cast shadow"),
        "p_asset" to ("الملف" to "Asset"), "p_tint" to ("التلوين" to "Tint"), "p_kind" to ("النوع" to "Type"),
        "p_intensity" to ("الشدة" to "Intensity"), "p_range" to ("المدى" to "Range"), "p_angle" to ("الزاوية" to "Angle"),
        "p_enabled" to ("مفعّل" to "Enabled"), "p_autoFit" to ("ملاءمة تلقائية" to "Auto fit"),
        "p_center" to ("المركز" to "Center"), "p_size" to ("الحجم" to "Size"), "p_speed" to ("السرعة" to "Speed"),
        "p_jumpSpeed" to ("قوة القفز" to "Jump speed"), "p_gravity" to ("الجاذبية" to "Gravity"),
        "p_eyeHeight" to ("ارتفاع العين" to "Eye height"), "p_radius" to ("نصف القطر" to "Radius"),
        "p_height" to ("الارتفاع" to "Height"),
        "o_Cube" to ("مكعب" to "Cube"), "o_Sphere" to ("كرة" to "Sphere"), "o_Plane" to ("أرضية" to "Plane"),
        "o_Cylinder" to ("أسطوانة" to "Cylinder"), "o_Cone" to ("مخروط" to "Cone"),
        "o_Point" to ("نقطي" to "Point"), "o_Spot" to ("كشاف" to "Spot"), "o_Sun" to ("شمس" to "Sun"),
        "rename_scene" to ("إعادة تسمية المشهد" to "Rename scene"), "dup_scene" to ("نسخ المشهد" to "Duplicate scene"),
        "del_scene" to ("حذف المشهد" to "Delete scene"), "open_scene" to ("فتح المشهد" to "Open scene"),
        "set_start" to ("تعيين كمشهد البداية" to "Set as start scene"), "start_mark" to ("(البداية)" to "(start)"),
        "last_scene" to ("لا يمكن حذف المشهد الأخير" to "The last scene can't be deleted"),
        "f_all" to ("الكل" to "All"), "f_models" to ("موديلات" to "Models"), "f_prefabs" to ("Prefabs" to "Prefabs"),
        "delete_asset" to ("حذف الملف؟" to "Delete this file?"), "clear" to ("مسح" to "Clear"),
        "log_empty" to ("لا توجد رسائل" to "No messages"), "panels" to ("اللوحات" to "Panels"),
        "scene_opened" to ("تم فتح المشهد" to "Scene opened"), "play_started" to ("بدء التشغيل" to "Play mode started"),
        "play_stopped" to ("توقف التشغيل" to "Play mode stopped"), "gl_ok" to ("الرسوميات جاهزة" to "Graphics ready"),
        "unsaved_ok" to ("تم الحفظ تلقائياً" to "Auto-saved"),
        "q_auto" to ("تلقائي" to "Auto"), "bloom" to ("التوهج (Bloom)" to "Bloom"),
        "dyn_res" to ("دقة ديناميكية" to "Dynamic resolution"), "device" to ("الجهاز" to "Device"),
        "c_Environment" to ("البيئة (Environment)" to "Environment"),
        "p_skyTop" to ("السماء (أعلى)" to "Sky (top)"), "p_skyBottom" to ("السماء (الأفق)" to "Sky (horizon)"),
        "p_fog" to ("الضباب" to "Fog"), "p_fogDensity" to ("كثافة الضباب" to "Fog density"), "p_fogColor" to ("لون الضباب" to "Fog color"),
        "p_exposure" to ("التعريض" to "Exposure"), "p_ambient" to ("الإضاءة المحيطة" to "Ambient light"),
        "p_bloom" to ("التوهج" to "Bloom"), "p_bloomThreshold" to ("حد التوهج" to "Bloom threshold"),
        "p_bloomIntensity" to ("شدة التوهج" to "Bloom intensity"),
        "env_hint" to ("لا يوجد تحديد — إعدادات بيئة المشهد:" to "Nothing selected — scene environment:"),
        "res_scale" to ("الدقة" to "Res"),
        "c_Rigidbody" to ("جسم صلب (Rigidbody)" to "Rigidbody"), "c_Animator" to ("أنيميشن (Animator)" to "Animator"),
        "c_AudioSource" to ("مصدر صوت (AudioSource)" to "Audio Source"),
        "p_mass" to ("الكتلة" to "Mass"), "p_drag" to ("المقاومة" to "Drag"), "p_bounciness" to ("الارتداد" to "Bounciness"),
        "p_friction" to ("الاحتكاك" to "Friction"), "p_useGravity" to ("جاذبية" to "Use gravity"), "p_isKinematic" to ("كينماتيكي (لا يتأثر بالفيزياء)" to "Kinematic"),
        "p_loop" to ("تكرار" to "Loop"), "p_pingPong" to ("ذهاب وإياب" to "Ping-pong"), "p_playOnStart" to ("تشغيل عند البدء" to "Play on start"),
        "p_keys" to ("المفاتيح" to "Keys"), "p_clip" to ("ملف الصوت" to "Clip"), "p_volume" to ("مستوى الصوت" to "Volume"),
        "p_spatial" to ("صوت ثلاثي الأبعاد" to "3D sound"), "p_minDistance" to ("أقرب مسافة" to "Min distance"), "p_maxDistance" to ("أبعد مسافة" to "Max distance"),
        "add_key" to ("+ مفتاح عند الثانية" to "+ Key at sec"), "clear_keys" to ("مسح المفاتيح" to "Clear keys"), "key_added" to ("أُضيف مفتاح بالوضع الحالي" to "Key recorded from the current transform"),
        "pick_clip" to ("اختيار ملف" to "Pick file"), "no_audio" to ("لا توجد ملفات صوت (wav/ogg/mp3) في الأصول" to "No audio files (wav/ogg/mp3) in Assets"),
        "c_Script" to ("سكربت (Lua)" to "Script (Lua)"), "c_NavAgent" to ("وكيل ملاحة (NavAgent AI)" to "Nav Agent (AI)"),
        "p_file" to ("ملف السكربت" to "Script file"), "p_target" to ("الهدف (اسم كائن أو Player)" to "Target (object name or Player)"),
        "p_stoppingDistance" to ("مسافة التوقف" to "Stopping distance"),
        "new_script" to ("سكربت جديد" to "New script"), "edit_script" to ("تحرير" to "Edit"), "script_name" to ("اسم السكربت" to "Script name"),
        "script_saved" to ("تم حفظ السكربت" to "Script saved"), "no_scripts" to ("لا توجد سكربتات (.lua) في الأصول" to "No scripts (.lua) in Assets"),
        "script_too_big" to ("الملف كبير جداً للتحرير هنا" to "File too large to edit here"),
        "objects" to ("عنصر" to "objects")
    )
}

fun Context.dp(v: Int): Int = (v * resources.displayMetrics.density + 0.5f).toInt()

fun Context.rounded(color: Int, radiusDp: Int = 10, strokeColor: Int = 0, strokeDp: Int = 0): GradientDrawable =
    GradientDrawable().apply {
        setColor(color)
        cornerRadius = dp(radiusDp).toFloat()
        if (strokeDp > 0) setStroke(dp(strokeDp), strokeColor)
    }

fun Context.pressable(normal: Int, pressed: Int, radiusDp: Int = 10): StateListDrawable =
    StateListDrawable().apply {
        addState(intArrayOf(android.R.attr.state_pressed), rounded(pressed, radiusDp))
        addState(intArrayOf(), rounded(normal, radiusDp))
    }

fun Context.tv(text: String, sp: Float = 14f, color: Int = C.TEXT, bold: Boolean = false): TextView =
    TextView(this).apply {
        this.text = text
        textSize = sp
        setTextColor(color)
        if (bold) setTypeface(typeface, android.graphics.Typeface.BOLD)
    }

fun Context.btn(text: String, accent: Boolean = false, sp: Float = 13f, ph: Int = 12, pv: Int = 8, onClick: () -> Unit): Button =
    Button(this).apply {
        this.text = text
        textSize = sp
        isAllCaps = false
        stateListAnimator = null
        minHeight = 0; minimumHeight = 0; minWidth = 0; minimumWidth = 0
        setTextColor(C.TEXT)
        setPadding(dp(ph), dp(pv), dp(ph), dp(pv))
        background = pressable(if (accent) C.ORANGE else C.PANEL2, if (accent) C.ORANGE_D else C.ORANGE_D)
        setOnClickListener { onClick() }
    }

fun Button.setActive(active: Boolean) {
    background = context.pressable(if (active) C.ORANGE else C.PANEL2, C.ORANGE_D)
}

fun Activity.showDialog(b: AlertDialog.Builder): AlertDialog {
    val d = b.create()
    d.show()
    d.window?.decorView?.layoutDirection = L.dir(this)
    return d
}

fun Activity.dialogBuilder(): AlertDialog.Builder =
    AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert)

fun Activity.askText(title: String, initial: String, onOk: (String) -> Unit) {
    val et = EditText(this).apply {
        setText(initial)
        setTextColor(C.TEXT)
        inputType = InputType.TYPE_CLASS_TEXT
        setSingleLine(true)
        setSelectAllOnFocus(true)
    }
    val box = android.widget.FrameLayout(this).apply { setPadding(dp(20), dp(8), dp(20), 0); addView(et) }
    showDialog(dialogBuilder().setTitle(title).setView(box)
        .setPositiveButton(L.t(this, "ok")) { _, _ -> onOk(et.text.toString().trim()) }
        .setNegativeButton(L.t(this, "cancel"), null))
}

fun View.hideKeyboard() {
    (context.getSystemService(Context.INPUT_METHOD_SERVICE) as InputMethodManager).hideSoftInputFromWindow(windowToken, 0)
}

/** Parses numbers typed with Arabic-Indic digits / Arabic decimal separators too. */
fun parseNum(s: String, def: Float): Float {
    val sb = StringBuilder()
    for (ch in s.trim()) {
        when (ch) {
            in '٠'..'٩' -> sb.append('0' + (ch - '٠'))
            in '۰'..'۹' -> sb.append('0' + (ch - '۰'))
            '٫', ',', '،' -> sb.append('.')
            '−', '–' -> sb.append('-')
            '٬' -> {}
            else -> sb.append(ch)
        }
    }
    return sb.toString().toFloatOrNull() ?: def
}

fun fmt(f: Float): String {
    var s = String.format(java.util.Locale.US, "%.3f", f).trimEnd('0').trimEnd('.')
    if (s == "-0" || s.isEmpty()) s = "0"
    return s
}

val Gravity_CENTER = Gravity.CENTER

/** Full-screen landscape presentation: hides the system bars and draws into the display cutout (notch) area. */
@Suppress("DEPRECATION")
fun Activity.goImmersive() {
    if (Build.VERSION.SDK_INT >= 28) {
        val lp = window.attributes
        lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
        window.attributes = lp
    }
    window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_LAYOUT_STABLE or
        View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or
        View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or View.SYSTEM_UI_FLAG_FULLSCREEN or View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
}

/** Keeps the content out of the notch / rounded corners: pads [root] by the cutout insets plus [basePx]. */
fun View.padForCutout(basePx: Int) {
    setPadding(basePx, basePx, basePx, basePx)
    setOnApplyWindowInsetsListener { v, ins ->
        if (Build.VERSION.SDK_INT >= 28) {
            val c = ins.displayCutout
            v.setPadding(basePx + (c?.safeInsetLeft ?: 0), basePx + (c?.safeInsetTop ?: 0),
                basePx + (c?.safeInsetRight ?: 0), basePx + (c?.safeInsetBottom ?: 0))
        }
        ins
    }
}
