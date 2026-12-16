package com.hindstudio.hindengine

/** In-editor console (Unity-style): engine, import, scene and graphics messages. Thread-safe. */
object ConsoleLog {
    const val INFO = 0
    const val WARN = 1
    const val ERROR = 2

    class Entry(val level: Int, val msg: String, val time: Long)

    private val items = ArrayList<Entry>()
    @Volatile var onChange: (() -> Unit)? = null

    fun add(level: Int, msg: String) {
        if (msg.isBlank()) return
        synchronized(items) {
            items.add(Entry(level, msg.trim(), System.currentTimeMillis()))
            while (items.size > 300) items.removeAt(0)
        }
        onChange?.invoke()
    }

    fun info(m: String) = add(INFO, m)
    fun warn(m: String) = add(WARN, m)
    fun error(m: String) = add(ERROR, m)

    fun snapshot(): List<Entry> = synchronized(items) { ArrayList(items) }
    fun clear() { synchronized(items) { items.clear() }; onChange?.invoke() }
    fun errorCount(): Int = synchronized(items) { items.count { it.level == ERROR } }
}
