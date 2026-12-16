#!/usr/bin/env bash
# Builds libhindengine for the PC, compiles the Kotlin sources and runs the JNI end-to-end test on a JVM.
# Needs: JDK/JRE 17+, kotlinc, an android.jar (only for type-checking), jni.h (JAVA_HOME/include or $JNI_INC), libgles-dev + libegl-dev.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$HERE/../.."
CPP="$ROOT/app/src/main/cpp"
KT="$ROOT/app/src/main/java/com/hindstudio/hindengine"
OUT="${TMPDIR:-/tmp}/hind_jvm_tests"
ANDROID_JAR="${ANDROID_JAR:-/opt/tools/android34.jar}"
JNI_INC="${JNI_INC:-/opt/tools/jni}"
STDLIB="$(dirname "$(command -v kotlinc)")/../lib/kotlin-stdlib.jar"
rm -rf "$OUT"; mkdir -p "$OUT/lib" "$OUT/classes"
mkdir -p "$OUT/lua"
for f in "$CPP"/third_party/lua/*.c; do gcc -O2 -fPIC -I "$CPP/third_party/lua" -c "$f" -o "$OUT/lua/$(basename "$f" .c).o"; done
g++ -std=c++17 -O1 -fPIC -shared -I "$JNI_INC" -I "$CPP/engine" -I "$CPP/third_party" -I "$CPP/third_party/lua" -I "$ROOT/tests/native/stubs" \
  "$CPP/jni_bridge.cpp" "$CPP"/engine/{Engine,SceneIO,Components,Physics,Nav,ScriptHost,Render,Model}.cpp "$OUT"/lua/*.o -lGLESv2 -lEGL -o "$OUT/lib/libhindengine.so"
kotlinc -no-stdlib -cp "$ANDROID_JAR:$STDLIB" -jvm-target 17 -d "$OUT/classes" "$KT"/*.kt "$HERE/JniEndToEnd.kt" 2>&1 | grep -v '^warning' || true
java -Djava.library.path="$OUT/lib" -cp "$OUT/classes:$STDLIB:$ANDROID_JAR" com.hindstudio.hindengine.JniEndToEndKt
