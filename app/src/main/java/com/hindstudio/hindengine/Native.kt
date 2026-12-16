package com.hindstudio.hindengine

/** JNI bridge to the C++ engine (libhindengine.so). All calls are thread-safe on the native side. */
object Native {
    init { System.loadLibrary("hindengine") }

    external fun create()
    external fun surfaceCreated()
    external fun surfaceChanged(w: Int, h: Int)
    external fun draw(dt: Float)
    external fun getError(): ByteArray

    external fun add(type: Int, name: ByteArray): Int
    external fun removeSelected()
    external fun duplicateSelected(): Int
    external fun select(id: Int)
    external fun getSelected(): Int
    external fun count(): Int
    external fun getNames(): ByteArray
    external fun getName(id: Int): ByteArray
    external fun setName(id: Int, name: ByteArray)
    external fun getProps(id: Int): FloatArray?
    external fun setProps(id: Int, p: FloatArray)

    external fun serialize(): ByteArray
    external fun deserialize(data: ByteArray, applyCamera: Boolean): Boolean
    external fun clear()

    external fun pick(x: Float, y: Float): Int
    external fun beginDrag(x: Float, y: Float): Boolean
    external fun drag(x: Float, y: Float, dx: Float, dy: Float)
    external fun endDrag()
    external fun orbit(dx: Float, dy: Float)
    external fun pan(dx: Float, dy: Float)
    external fun zoom(f: Float)
    external fun setTool(t: Int)
    external fun setAxis(a: Int)
    external fun setOptions(grid: Boolean, fog: Boolean)

    external fun setPlay(on: Boolean)
    external fun moveInput(x: Float, y: Float)
    external fun look(dx: Float, dy: Float)
    external fun jump()

    // phase 2: models, lights, quality
    external fun getType(id: Int): Int
    external fun setAssetRoot(path: ByteArray)
    external fun setQuality(shadowRes: Int, maxTex: Int)
    external fun getModelError(): ByteArray
    external fun addModel(asset: ByteArray, name: ByteArray): Int
    external fun preloadModels(): Int

    // phase 3 / stage 1: hierarchy, components (inspector), prefabs
    external fun getTree(): ByteArray
    external fun describe(id: Int): ByteArray
    external fun setProp(id: Int, comp: Int, key: ByteArray, value: ByteArray): Boolean
    external fun addComponent(id: Int, type: ByteArray): Boolean
    external fun removeComponent(id: Int, type: ByteArray): Boolean
    external fun setActive(id: Int, on: Boolean): Boolean
    external fun isActive(id: Int): Boolean
    external fun setTag(id: Int, tag: ByteArray)
    external fun setParent(id: Int, parent: Int): Boolean
    external fun getParent(id: Int): Int
    external fun savePrefab(id: Int): ByteArray
    external fun instantiatePrefab(data: ByteArray): Int
    external fun focusSelected()

    // stage 2: environment, post-processing, device info
    external fun describeEnv(): ByteArray
    external fun setEnvProp(key: ByteArray, value: ByteArray): Boolean
    external fun setPostFx(on: Boolean)
    external fun getGlInfo(): ByteArray
    external fun getStats(): ByteArray
    external fun takeWarning(): ByteArray

    // stage 3: animation + audio
    external fun animAddKey(id: Int, t: Float): Boolean
    external fun animClear(id: Int): Boolean
    external fun getAudio(): ByteArray

    // stage 4: scripting log ("I:msg" / "E:msg" lines)
    external fun takeScriptLog(): ByteArray

    fun str(b: ByteArray) = String(b, Charsets.UTF_8)
    fun bytes(s: String) = s.toByteArray(Charsets.UTF_8)
}
