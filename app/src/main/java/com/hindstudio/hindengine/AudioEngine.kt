package com.hindstudio.hindengine

import android.media.AudioAttributes
import android.media.SoundPool
import java.io.File

/**
 * Plays the AudioSources of the scene during Play mode. The engine (C++) computes the 3D gain / stereo pan of every
 * source each frame ([Native.getAudio]); this class only feeds those volumes to a SoundPool.
 * Short clips (wav/ogg/mp3) are supported; each clip starts once per Play session (or loops if "loop" is on).
 */
class AudioEngine(private val assets: File) {
    class Voice(val id: Int, val clip: String, val left: Float, val right: Float, val loop: Boolean)

    private val pool: SoundPool = SoundPool.Builder().setMaxStreams(16).setAudioAttributes(
        AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build()
    ).build()
    private val sounds = HashMap<String, Int>()      // clip name -> soundId (-1 = missing file)
    private val ready = HashSet<Int>()
    private val streams = HashMap<Int, Int>()        // GameObject id -> stream id
    private val started = HashMap<Int, String>()

    init { pool.setOnLoadCompleteListener { _, id, status -> if (status == 0) synchronized(ready) { ready.add(id) } } }

    fun update() {
        val voices = parse(Native.str(Native.getAudio()))
        val alive = HashSet<Int>()
        for (v in voices) {
            alive.add(v.id)
            val sid = sounds.getOrPut(v.clip) {
                val f = File(assets, v.clip)
                if (f.isFile) pool.load(f.absolutePath, 1) else { ConsoleLog.warn("Audio clip not found: ${v.clip}"); -1 }
            }
            if (sid < 0 || !synchronized(ready) { ready.contains(sid) }) continue
            val st = streams[v.id]
            if (st == null || started[v.id] != v.clip) {
                streams[v.id] = pool.play(sid, v.left, v.right, 1, if (v.loop) -1 else 0, 1f)
                started[v.id] = v.clip
            } else pool.setVolume(st, v.left, v.right)
        }
        for (id in streams.keys.toList()) if (id !in alive) { streams.remove(id)?.let { pool.stop(it) }; started.remove(id) }
    }

    fun stop() { streams.values.forEach { pool.stop(it) }; streams.clear(); started.clear() }
    fun release() { stop(); pool.release() }

    companion object {
        fun parse(text: String): List<Voice> = text.split('\n').mapNotNull { ln ->
            val f = ln.split('\t')
            if (f.size < 5) null else Voice(f[0].toIntOrNull() ?: return@mapNotNull null, f[1], f[2].toFloatOrNull() ?: 0f, f[3].toFloatOrNull() ?: 0f, f[4] == "1")
        }
    }
}
