package com.hindstudio.hindengine

import android.content.Context
import java.io.File

// Project layout: files/projects/NAME/ with project.cfg, scenes/SCENE.hscene and an assets folder.
object ProjectStore {
    fun root(c: Context) = File(c.filesDir, "projects").apply { mkdirs() }

    fun sanitize(s: String): String =
        s.replace(Regex("[\\\\/:*?\"<>|\\t\\n\\r]"), " ").trim().take(40)

    fun list(c: Context): List<File> =
        root(c).listFiles { f -> f.isDirectory }?.sortedByDescending { lastActivity(it) } ?: emptyList()

    fun lastActivity(p: File): Long {
        var m = p.lastModified()
        File(p, "scenes").listFiles()?.forEach { if (it.lastModified() > m) m = it.lastModified() }
        return m
    }

    fun create(c: Context, rawName: String): File? {
        val base = sanitize(rawName)
        if (base.isEmpty()) return null
        var dir = File(root(c), base)
        var n = 2
        while (dir.exists()) { dir = File(root(c), "$base $n"); n++ }
        if (!dir.mkdirs()) return null
        File(dir, "scenes").mkdirs()
        File(dir, "assets").mkdirs()
        writeScene(dir, "Main", defaultScene().toByteArray(Charsets.UTF_8))
        setLastScene(dir, "Main")
        return dir
    }

    fun delete(p: File) { p.deleteRecursively() }

    fun scenesDir(p: File) = File(p, "scenes").apply { mkdirs() }
    fun assetsDir(p: File) = File(p, "assets").apply { mkdirs() }

    fun scenes(p: File): List<String> =
        scenesDir(p).listFiles { f -> f.extension == "hscene" }?.map { it.nameWithoutExtension }?.sorted() ?: emptyList()

    fun readScene(p: File, name: String): ByteArray? {
        val f = File(scenesDir(p), "$name.hscene")
        return if (f.exists()) f.readBytes() else null
    }

    fun writeScene(p: File, name: String, data: ByteArray) {
        val f = File(scenesDir(p), "$name.hscene")
        val tmp = File(scenesDir(p), "$name.hscene.tmp")
        tmp.writeBytes(data)
        if (!tmp.renameTo(f)) { f.writeBytes(data); tmp.delete() }
    }

    fun createScene(p: File, raw: String): String? {
        var base = sanitize(raw)
        if (base.isEmpty()) return null
        var name = base
        var n = 2
        while (File(scenesDir(p), "$name.hscene").exists()) { name = "$base $n"; n++ }
        writeScene(p, name, defaultScene().toByteArray(Charsets.UTF_8))
        return name
    }

    // project.cfg: simple key=value lines (lastScene, startScene, ... later: game name / package for export)
    fun cfgGet(p: File, key: String): String? {
        val cfg = File(p, "project.cfg")
        if (!cfg.exists()) return null
        return cfg.readLines().firstOrNull { it.startsWith("$key=") }?.substringAfter("=")
    }

    fun cfgSet(p: File, key: String, value: String) {
        val cfg = File(p, "project.cfg")
        val lines = if (cfg.exists()) cfg.readLines().filter { it.isNotBlank() && !it.startsWith("$key=") } else emptyList()
        cfg.writeText((lines + "$key=$value").joinToString("\n") + "\n")
    }

    fun lastScene(p: File): String {
        val v = cfgGet(p, "lastScene")
        val all = scenes(p)
        return if (v != null && all.contains(v)) v else (all.firstOrNull() ?: "Main")
    }

    fun setLastScene(p: File, name: String) { cfgSet(p, "lastScene", name) }

    /** The scene a built game opens first (used by the exporter in a later stage). Defaults to the first scene. */
    fun startScene(p: File): String {
        val v = cfgGet(p, "startScene")
        val all = scenes(p)
        return if (v != null && all.contains(v)) v else (all.firstOrNull() ?: "Main")
    }

    fun setStartScene(p: File, name: String) { cfgSet(p, "startScene", name) }

    fun renameScene(p: File, old: String, raw: String): String? {
        val base = sanitize(raw)
        if (base.isEmpty() || base == old) return null
        if (File(scenesDir(p), "$base.hscene").exists()) return null
        val from = File(scenesDir(p), "$old.hscene")
        if (!from.exists() || !from.renameTo(File(scenesDir(p), "$base.hscene"))) return null
        if (cfgGet(p, "startScene") == old) setStartScene(p, base)
        if (cfgGet(p, "lastScene") == old) setLastScene(p, base)
        return base
    }

    fun duplicateScene(p: File, name: String): String? {
        val data = readScene(p, name) ?: return null
        var n = "$name copy"
        var i = 2
        while (File(scenesDir(p), "$n.hscene").exists()) { n = "$name copy $i"; i++ }
        writeScene(p, n, data)
        return n
    }

    /** Deletes a scene; the last remaining scene can't be deleted. */
    fun deleteScene(p: File, name: String): Boolean {
        if (scenes(p).size <= 1) return false
        val ok = File(scenesDir(p), "$name.hscene").delete()
        if (ok) {
            if (cfgGet(p, "startScene") == name) setStartScene(p, scenes(p).first())
            if (cfgGet(p, "lastScene") == name) setLastScene(p, scenes(p).first())
        }
        return ok
    }

    fun writePrefab(p: File, rawName: String, data: ByteArray): String? {
        val base = sanitize(rawName)
        if (base.isEmpty() || data.isEmpty()) return null
        var name = base
        var n = 2
        while (File(assetsDir(p), "$name.hprefab").exists()) { name = "$base $n"; n++ }
        File(assetsDir(p), "$name.hprefab").writeBytes(data)
        return "$name.hprefab"
    }

    /** New scene (HIND_SCENE v2): ground + a few objects + sun + a player start so the viewport is never empty and Play works. */
    fun defaultScene(): String = listOf(
        "HIND_SCENE\t2",
        "CAM\t35\t25\t12\t0\t0.5\t0",
        "G\t1\t0\t1\t0,0,0\t0,0,0\t40,1,40\tGround\tUntagged",
        "C\t1\tMeshRenderer\tmesh=2\tcolor=0.45,0.5,0.45\tmetallic=0\troughness=0.9\tcastShadow=0",
        "G\t2\t0\t1\t0,0.5,0\t0,0,0\t1,1,1\tCube\tUntagged",
        "C\t2\tMeshRenderer\tmesh=0\tcolor=1,0.45,0.1\tmetallic=0\troughness=0.5\tcastShadow=1",
        "C\t2\tBoxCollider\tenabled=1\tautoFit=1\tcenter=0,0,0\tsize=1,1,1",
        "G\t3\t0\t1\t2,0.5,0\t0,0,0\t1,1,1\tSphere\tUntagged",
        "C\t3\tMeshRenderer\tmesh=1\tcolor=0.75,0.78,0.85\tmetallic=0.95\troughness=0.2\tcastShadow=1",
        "C\t3\tBoxCollider\tenabled=1\tautoFit=1\tcenter=0,0,0\tsize=1,1,1",
        "G\t4\t0\t1\t0,6,0\t40,30,0\t1,1,1\tSun\tUntagged",
        "C\t4\tLight\tkind=2\tcolor=1,0.94,0.85\tintensity=1\trange=10\tangle=35",
        "G\t5\t0\t1\t0,0,6\t0,0,0\t1,1,1\tPlayer Start\tPlayer",
        "C\t5\tPlayerController\tspeed=4.5\tjumpSpeed=5.5\tgravity=14\teyeHeight=1.65\tradius=0.3\theight=1.8"
    ).joinToString("\n") + "\n"
}
