// End-to-end test of the Kotlin <-> JNI <-> C++ path on a desktop JVM (no GL, no Android classes needed).
// Run with tests/jvm/run_jvm_tests.sh
package com.hindstudio.hindengine

import java.io.File
import kotlin.system.exitProcess

var pass = 0
var fail = 0
fun check(c: Boolean, what: String) { if (c) pass++ else { fail++; println("  FAIL: $what") } }

fun main() {
    Native.create()

    println("[default scene through JNI]")
    val ok = Native.deserialize(Native.bytes(ProjectStore.defaultScene()), true)
    check(ok, "default scene deserializes")
    check(Native.count() == 5, "default scene has 5 objects, got ${Native.count()}")
    val rows = parseTree()
    check(rows.size == 5, "tree rows")
    check(rows.map { it.name } == listOf("Ground", "Cube", "Sphere", "Sun", "Player Start"), "tree order/names: ${rows.map { it.name }}")
    check(rows.first { it.name == "Sun" }.kind == 5, "sun kind code")
    check(rows.first { it.name == "Player Start" }.kind == 6, "player kind code")
    val cube = rows.first { it.name == "Cube" }
    val d = parseDescribe(Native.str(Native.describe(cube.id)))
    check(d != null && d.comps.map { it.name } == listOf("Transform", "MeshRenderer", "BoxCollider"), "cube components ${d?.comps?.map { it.name }}")
    val mesh = d!!.comps[1]
    check(mesh.props.map { it.key } == listOf("mesh", "color", "metallic", "roughness", "castShadow"), "mesh props")
    check(mesh.props.first { it.key == "mesh" }.extra == "Cube,Sphere,Plane,Cylinder,Cone", "enum options travel over JNI")

    println("[editing through the same calls the Inspector makes]")
    check(Native.setProp(cube.id, 0, Native.bytes("pos"), Native.bytes("3,1,-2")), "set pos")
    check(Native.setProp(cube.id, 1, Native.bytes("metallic"), Native.bytes("0.25")), "set metallic")
    check(!Native.setProp(cube.id, 1, Native.bytes("metallic"), Native.bytes("oops")), "reject bad number")
    val d2 = parseDescribe(Native.str(Native.describe(cube.id)))!!
    check(d2.comps[0].props[0].value.startsWith("3,1,-2"), "pos readback ${d2.comps[0].props[0].value}")
    check(d2.comps[1].props.first { it.key == "metallic" }.value.toFloat() == 0.25f, "metallic readback")

    println("[unicode names]")
    Native.select(cube.id)
    Native.setName(cube.id, Native.bytes("مكعب ١ – Cube"))
    check(Native.str(Native.getName(cube.id)) == "مكعب ١ – Cube", "arabic name round trip")
    val dd = parseDescribe(Native.str(Native.describe(cube.id)))!!
    check(dd.name == "مكعب ١ – Cube", "arabic name in describe")
    val saved = Native.str(Native.serialize())
    Native.clear()
    check(Native.deserialize(Native.bytes(saved), false), "reload saved scene")
    check(parseTree().any { it.name == "مكعب ١ – Cube" }, "arabic name survives save/load")

    println("[hierarchy]")
    val empty = Native.add(9, Native.bytes("Group"))
    val c2 = parseTree().first { it.name == "Sphere" }.id
    check(Native.setParent(c2, empty), "parent sphere under group")
    check(Native.getParent(c2) == empty, "getParent")
    check(!Native.setParent(empty, c2), "cycle rejected")
    val t = parseTree()
    check(t.first { it.id == c2 }.depth == 1 && t.first { it.id == empty }.hasChildren, "depth/hasChildren")
    check(Native.setActive(empty, false) && !Native.isActive(empty), "set inactive")
    Native.select(empty)
    val dup = Native.duplicateSelected()
    check(dup > 0 && parseTree().count { it.name.startsWith("Group") } == 2, "duplicate subtree")
    check(Native.addComponent(empty, Native.bytes("BoxCollider")), "add BoxCollider")
    check(!Native.addComponent(empty, Native.bytes("BoxCollider")), "no duplicate component")
    check(Native.removeComponent(empty, Native.bytes("BoxCollider")), "remove component")

    println("[prefab]")
    val pf = Native.savePrefab(empty)
    check(pf.isNotEmpty() && Native.str(pf).startsWith("HIND_PREFAB"), "prefab bytes")
    val before = Native.count()
    val inst = Native.instantiatePrefab(pf)
    check(inst > 0 && Native.count() == before + 2, "instantiate adds the whole subtree")
    check(Native.instantiatePrefab(Native.bytes("junk")) == -1, "bad prefab rejected")

    println("[phase 1/2 compatibility]")
    val legacy = "HIND_SCENE\t1\nCAM\t35\t25\t12\t0\t0.5\t0\nO\t1\t2\t0\t0\t0\t0\t0\t0\t40\t1\t40\t0.45\t0.5\t0.45\t0\t0.9\tGround\nO\t2\t0\t0\t0.5\t0\t0\t0\t0\t1\t1\t1\t1\t0.45\t0.1\t0\t0.5\tCube\n"
    Native.clear()
    check(Native.deserialize(Native.bytes(legacy), true) && Native.count() == 2, "v1 scene opens")
    check(Native.getType(2) == 0 && Native.getType(1) == 2, "legacy type codes")
    val props = Native.getProps(2)
    check(props != null && props.size == 17 && props[9] == 1f, "legacy getProps")
    check(Native.str(Native.serialize()).startsWith("HIND_SCENE\t2"), "re-saved as v2")

    println("[project store: scenes + config]")
    val proj = File(System.getProperty("java.io.tmpdir"), "hind_proj_${System.nanoTime()}")
    ProjectStore.scenesDir(proj); ProjectStore.assetsDir(proj)
    ProjectStore.writeScene(proj, "Main", ProjectStore.defaultScene().toByteArray())
    check(ProjectStore.scenes(proj) == listOf("Main"), "one scene")
    check(!ProjectStore.deleteScene(proj, "Main"), "last scene can't be deleted")
    val l2 = ProjectStore.createScene(proj, "Level 2")
    check(l2 == "Level 2" && ProjectStore.scenes(proj).size == 2, "create scene")
    check(ProjectStore.renameScene(proj, "Level 2", "Level_B") == "Level_B", "rename scene")
    check(ProjectStore.renameScene(proj, "Level_B", "Main") == null, "rename onto existing name refused")
    ProjectStore.setStartScene(proj, "Level_B")
    ProjectStore.setLastScene(proj, "Main")
    check(ProjectStore.startScene(proj) == "Level_B" && ProjectStore.lastScene(proj) == "Main", "cfg keeps both keys")
    check(ProjectStore.renameScene(proj, "Level_B", "Boss") == "Boss" && ProjectStore.startScene(proj) == "Boss", "start scene follows rename")
    val cp = ProjectStore.duplicateScene(proj, "Boss")
    check(cp == "Boss copy" && ProjectStore.scenes(proj).size == 3, "duplicate scene")
    check(ProjectStore.deleteScene(proj, "Boss") && ProjectStore.startScene(proj) != "Boss", "start scene falls back after delete")
    check(ProjectStore.writePrefab(proj, "My/Prefab", pf) == "My Prefab.hprefab", "prefab file name sanitized")
    check(ProjectStore.writePrefab(proj, "My/Prefab", pf) == "My Prefab 2.hprefab", "prefab name uniqueness")
    check(ProjectStore.writePrefab(proj, "  ", pf) == null, "empty prefab name refused")
    proj.deleteRecursively()

    println("[parsers survive junk]")
    check(parseDescribe("") == null && parseDescribe("garbage\nP\tx") == null, "parseDescribe junk")
    check(parseTree().isNotEmpty(), "tree still readable")
    Native.deserialize(Native.bytes("HIND_SCENE\t2\nG\t1\t1\t1\t0,0,0\t0,0,0\t1,1,1\tLoop\tUntagged\n"), false)
    check(parseTree().size == 1, "self-parented object is listed once")

    println("[environment through JNI]")
    Native.clear()
    val env0 = Native.str(Native.describeEnv())
    check(env0.contains("P\tbloom\tb\t1") && env0.contains("P\texposure\tf\t1"), "describeEnv")
    check(Native.setEnvProp(Native.bytes("exposure"), Native.bytes("1.5")), "setEnvProp")
    check(!Native.setEnvProp(Native.bytes("exposure"), Native.bytes("abc")), "bad env value rejected")
    val saved2 = Native.str(Native.serialize())
    check(saved2.contains("\nENV\t") && saved2.contains("exposure=1.5"), "ENV saved in scene")
    Native.clear()
    check(Native.deserialize(Native.bytes(saved2), true) && Native.str(Native.describeEnv()).contains("\tf\t1.5\t"), "ENV restored")
    Native.setPostFx(false); Native.setPostFx(true)
    check(Native.str(Native.getStats()) == "0,0,0", "stats before any frame")
    check(Native.str(Native.takeWarning()).isEmpty(), "no warnings without a GL context")

    println("[device profile]")
    fun dev(ram: Int, cores: Int, hz: Int, gpu: String, sdk: Int = 33, low: Boolean = false) = DeviceProfile.Info(ram, cores, hz, gpu, sdk, low)
    check(DeviceProfile.tier(dev(1500, 4, 60, "Mali-400 MP", 24, true)) == 0, "old low-RAM phone = low")
    check(DeviceProfile.tier(dev(4000, 8, 60, "Adreno (TM) 308")) == 0, "weak GPU = low even with 8 cores")
    check(DeviceProfile.tier(dev(2500, 8, 60, "Mali-G52")) == 0, "<3GB RAM = low")
    check(DeviceProfile.tier(dev(4000, 8, 60, "Mali-G52")) == 1, "mid phone = medium")
    check(DeviceProfile.tier(dev(8000, 8, 120, "Adreno (TM) 740")) == 2, "flagship = high")
    check(DeviceProfile.tier(dev(8000, 8, 120, "Adreno (TM) 540")) == 1, "older mid GPU capped at medium")
    check(DeviceProfile.tier(dev(8000, 8, 60, "")) == 2, "unknown GPU name is not treated as weak")
    val low = DeviceProfile.auto(dev(2000, 4, 60, "Mali-400"))
    check(low.shadowRes == 0 && !low.bloom && low.fpsCap == 30 && low.renderScale < 0.7f, "low tier: no shadows, no bloom, 30 fps")
    val hi = DeviceProfile.auto(dev(12000, 8, 120, "Adreno (TM) 750"))
    check(hi.shadowRes == 2048 && hi.bloom && hi.fpsCap == 120 && hi.renderScale == 1f, "high tier: full effects, 120 fps")
    check(DeviceProfile.auto(dev(12000, 8, 90, "Adreno (TM) 750")).fpsCap == 90, "fps follows the screen rate")
    check(DeviceProfile.allowedFps(60) == listOf(30, 60) && DeviceProfile.allowedFps(120) == listOf(30, 60, 90, 120), "allowed fps lists")
    check(DeviceProfile.allowedFps(90) == listOf(30, 60, 90), "90 Hz list")
    check(DeviceProfile.clampFps(120, 60) == 60 && DeviceProfile.clampFps(45, 120) == 30 && DeviceProfile.clampFps(90, 120) == 90, "clampFps")
    check(DeviceProfile.manual(2, dev(3000, 8, 60, "x"), 120).fpsCap == 60, "manual high on a 60 Hz screen caps at 60")
    check(DeviceProfile.manual(0, dev(8000, 8, 60, "x"), 60).bloom == false, "manual low has no bloom")

    println("[dynamic resolution]")
    val dr = DynamicResolution(60, 0.5f, 1f)
    check(dr.update(60) == null && dr.scale == 1f, "stable at target")
    check(dr.update(40) == null, "one slow sample does not change anything")
    check(dr.update(40) == 0.9f, "second slow sample lowers the scale")
    repeat(2) { dr.update(30) }
    check(dr.scale == 0.8f, "keeps lowering while slow: ${dr.scale}")
    repeat(40) { dr.update(20) }
    check(dr.scale == 0.5f, "never below the minimum: ${dr.scale}")
    var ups = 0
    repeat(5) { if (dr.update(60) != null) ups++ }
    check(ups == 0 && dr.scale == 0.5f, "raises only after sustained headroom")
    check(dr.update(60) == 0.55f, "slow, small step up")
    repeat(100) { dr.update(60) }
    check(dr.scale == 1f, "recovers fully: ${dr.scale}")
    val mid = DynamicResolution(60, 0.5f, 1f)
    repeat(20) { mid.update(56) }      // between 88% and 97% of target: hold still
    check(mid.scale == 1f, "hysteresis band holds the scale")
    check(DynamicResolution(60, 0.5f, 1f).update(0) == null, "ignores fps 0")

    println("[physics / animation / audio through JNI]")
    Native.clear()
    val box = Native.add(0, Native.bytes("Crate"))
    Native.setProp(box, 0, Native.bytes("pos"), Native.bytes("0,6,0"))
    check(Native.addComponent(box, Native.bytes("Rigidbody")) && Native.addComponent(box, Native.bytes("Animator")), "add Rigidbody + Animator")
    check(!Native.animAddKey(box, -2f) && Native.animAddKey(box, 0f) && Native.animAddKey(box, 1.5f), "animAddKey")
    val dc = parseDescribe(Native.str(Native.describe(box)))!!
    check(dc.comps.map { it.name } == listOf("Transform", "MeshRenderer", "BoxCollider", "Rigidbody", "Animator"), "components ${dc.comps.map { it.name }}")
    val an = dc.comps.first { it.name == "Animator" }
    check(an.props.any { it.key == "keys" && it.value == "2 keys / 1.50 s" } && an.props.none { it.key.startsWith("_") }, "animator info shown, data hidden")
    val rb = dc.comps.first { it.name == "Rigidbody" }
    check(rb.props.map { it.key } == listOf("mass", "useGravity", "isKinematic", "drag", "bounciness", "friction"), "rigidbody props")
    val src = Native.add(9, Native.bytes("Radio"))
    check(Native.addComponent(src, Native.bytes("AudioSource")), "add AudioSource")
    val ci = parseDescribe(Native.str(Native.describe(src)))!!.comps.first { it.name == "AudioSource" }
    check(ci.props.first { it.key == "clip" }.extra == "rw", "clip is an editable string")
    check(Native.setProp(src, ci.index, Native.bytes("clip"), Native.bytes("song.ogg")), "set clip")
    check(AudioEngine.parse(Native.str(Native.getAudio())).isEmpty(), "no audio outside Play mode")
    Native.setPlay(true)
    val voices = AudioEngine.parse(Native.str(Native.getAudio()))
    check(voices.size == 1 && voices[0].clip == "song.ogg" && voices[0].id == src, "voice reported in Play mode")
    Native.setPlay(false)
    val after = parseDescribe(Native.str(Native.describe(box)))!!.comps[0].props[0].value
    check(after.startsWith("0,6,0"), "Play does not change the saved position: $after")
    check(AudioEngine.parse("garbage\n1\tx").isEmpty(), "audio parser ignores junk")

    println("[scripting + AI through JNI]")
    val adir = File(System.getProperty("java.io.tmpdir"), "hind_assets_${System.nanoTime()}").apply { mkdirs() }
    File(adir, "hello.lua").writeText("function onStart() log('hi from lua', self:getName()) end\nlog('chunk ran')\n")
    File(adir, "broken.lua").writeText("this is not lua")
    Native.clear()
    Native.setAssetRoot(Native.bytes(adir.absolutePath))
    val so = Native.add(0, Native.bytes("Scripted"))
    check(Native.addComponent(so, Native.bytes("Script")) && Native.addComponent(so, Native.bytes("NavAgent")), "add Script + NavAgent")
    val sc = parseDescribe(Native.str(Native.describe(so)))!!
    val scriptComp = sc.comps.first { it.name == "Script" }
    check(scriptComp.props.single().key == "file" && scriptComp.props.single().extra == "rw", "Script has an editable file property")
    check(sc.comps.first { it.name == "NavAgent" }.props.map { it.key } == listOf("enabled", "target", "speed", "stoppingDistance", "radius"), "NavAgent props")
    check(Native.setProp(so, scriptComp.index, Native.bytes("file"), Native.bytes("hello.lua")), "set script file")
    val bo = Native.add(0, Native.bytes("Broken"))
    Native.addComponent(bo, Native.bytes("Script"))
    Native.setProp(bo, 3, Native.bytes("file"), Native.bytes("broken.lua"))
    val savedBefore = Native.str(Native.serialize())
    Native.setPlay(true)
    val logText = Native.str(Native.takeScriptLog())
    check(logText.contains("I:chunk ran") && logText.contains("I:hi from lua  Scripted"), "Lua ran through JNI: $logText")
    check(logText.lines().any { it.startsWith("E:") && it.contains("broken.lua") }, "syntax error reported as E: line")
    check(Native.str(Native.takeScriptLog()).isEmpty(), "log is consumed")
    check(Native.str(Native.serialize()) == savedBefore, "serialize during Play returns the original scene")
    Native.setPlay(false)
    check(Native.str(Native.serialize()) == savedBefore, "scene unchanged after Play")
    adir.deleteRecursively()

    println("\n$pass checks passed, $fail failed")
    exitProcess(if (fail == 0) 0 else 1)
}
