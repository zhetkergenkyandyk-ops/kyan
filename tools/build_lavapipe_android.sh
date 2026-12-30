#!/bin/bash
# Встроенный Vulkan 1.3 для APK: Mesa lavapipe (программный Vulkan) под Android arm64.
# Результат: libvulkan_lvp.so — кладётся рядом с libquanta.so (android/arm64-v8a/), редактор добавляет его в APK.
# Движок грузит его сам (dlopen + vk_icdGetInstanceProcAddr, без загрузчика Vulkan), если у устройства нет Vulkan 1.3.
#
# Нужно: Android NDK r27, cmake, ninja, meson (pip), mako, pyyaml, packaging, bison, flex, glslangValidator,
# хостовый LLVM 18 (llvm-tblgen и llvm-config — только для списка библиотек; он не попадает в результат).
#   NDK=/opt/android/android-ndk-r27c WORK=/opt/vk tools/build_lavapipe_android.sh
set -e
NDK=${NDK:-/opt/android/android-ndk-r27c}
WORK=${WORK:-/opt/vk}
HOSTLLVM=${HOSTLLVM:-/usr/lib/llvm-18}
TC=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin
mkdir -p "$WORK/src" "$WORK/tools"
cd "$WORK/src"
[ -d llvm-project-18.1.8.src ] || { curl -LO https://github.com/llvm/llvm-project/releases/download/llvmorg-18.1.8/llvm-project-18.1.8.src.tar.xz
  tar xf llvm-project-18.1.8.src.tar.xz llvm-project-18.1.8.src/llvm llvm-project-18.1.8.src/cmake llvm-project-18.1.8.src/third-party; }
[ -d mesa-25.2.8 ] || { curl -LO https://archive.mesa3d.org/mesa-25.2.8.tar.xz && tar xf mesa-25.2.8.tar.xz; }

# 1. LLVM 18 (только AArch64, статически, без инструментов). Пример-плагин Hello не линкуется с -Wl,--no-undefined NDK — выключаем.
echo "# disabled for Android cross build" > llvm-project-18.1.8.src/llvm/lib/Transforms/Hello/CMakeLists.txt
cmake -S llvm-project-18.1.8.src/llvm -B "$WORK/llvm-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 \
  -DCMAKE_INSTALL_PREFIX="$WORK/llvm-android" -DLLVM_TARGETS_TO_BUILD=AArch64 \
  -DLLVM_HOST_TRIPLE=aarch64-linux-android29 -DLLVM_DEFAULT_TARGET_TRIPLE=aarch64-linux-android29 \
  -DLLVM_TABLEGEN=$HOSTLLVM/bin/llvm-tblgen -DLLVM_BUILD_TOOLS=OFF -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_EXAMPLES=OFF \
  -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_INCLUDE_DOCS=OFF -DLLVM_INCLUDE_UTILS=OFF -DLLVM_ENABLE_BINDINGS=OFF \
  -DLLVM_ENABLE_ZLIB=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_TERMINFO=OFF -DLLVM_ENABLE_LIBEDIT=OFF -DLLVM_ENABLE_LIBXML2=OFF
ninja -C "$WORK/llvm-build" install

# 2. llvm-config для meson: граф компонентов берётся у хостового LLVM 18, библиотеки — из сборки под arm64
cat > "$WORK/tools/llvm-config" <<EOF
#!/usr/bin/env python3
import sys, subprocess, os
P='$WORK/llvm-android'; HOST='$HOSTLLVM/bin/llvm-config'
args=sys.argv[1:]; flags=[a for a in args if a.startswith('-')]; mods=[a for a in args if not a.startswith('-')]
mods=['aarch64' if m in ('native','nativecodegen') else m for m in mods] or ['all']
def names():   # ld.lld находит символы в архивах в любом порядке: отдаём все библиотеки LLVM, лишнее уберёт --gc-sections
    return sorted(n for n in os.listdir(os.path.join(P,'lib')) if n.startswith('libLLVM') and n.endswith('.a'))
D={'--version':'18.1.8','--targets-built':'AArch64','--shared-mode':'static','--has-rtti':'NO','--assertion-mode':'OFF',
   '--build-mode':'Release','--prefix':P,'--bindir':P+'/bin','--libdir':P+'/lib','--includedir':P+'/include',
   '--cppflags':'-I%s/include -D__STDC_CONSTANT_MACROS -D__STDC_FORMAT_MACROS -D__STDC_LIMIT_MACROS'%P,
   '--cflags':'-I%s/include -D__STDC_CONSTANT_MACROS -D__STDC_FORMAT_MACROS -D__STDC_LIMIT_MACROS'%P,
   '--cxxflags':'-I%s/include -std=c++17 -fno-exceptions -funwind-tables -fno-rtti -D__STDC_CONSTANT_MACROS -D__STDC_FORMAT_MACROS -D__STDC_LIMIT_MACROS'%P,
   '--ldflags':'-L%s/lib'%P,'--system-libs':'-lm'}
out=[]
for f in flags:
    if f in D: out.append(D[f])
    elif f=='--components': out.append(subprocess.run([HOST,'--components'],capture_output=True,text=True).stdout.strip())
    elif f in ('--link-static','--link-shared'): pass
    elif f=='--libs': out.append(' '.join('-l'+n[3:-2] for n in names()))
    elif f=='--libnames': out.append(' '.join(names()))
    elif f=='--libfiles': out.append(' '.join(os.path.join(P,'lib',n) for n in names()))
    else: sys.exit('unknown '+f)
print('\n'.join(out))
EOF
chmod +x "$WORK/tools/llvm-config"
# Mesa под Android ждёт внутренние заголовки платформы (log/log.h, cutils/properties.h) — обёртки над публичным NDK
mkdir -p "$WORK/shim/log" "$WORK/shim/cutils"
cat > "$WORK/shim/log/log.h" <<'EOF'
#pragma once
#include <android/log.h>
#ifndef LOG_TAG
#define LOG_TAG "MESA"
#endif
#define LOG_PRI(prio, tag, ...) __android_log_print(prio, tag, __VA_ARGS__)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define ALOGD(...) __android_log_print(ANDROID_LOG_DEBUG, LOG_TAG, __VA_ARGS__)
#define ALOGV(...) ((void)0)
EOF
cat > "$WORK/shim/cutils/properties.h" <<'EOF'
#pragma once
#include <sys/system_properties.h>
#include <string.h>
#define PROPERTY_KEY_MAX PROP_NAME_MAX
#define PROPERTY_VALUE_MAX PROP_VALUE_MAX
static inline int property_get(const char* key, char* value, const char* def) {
  int n = __system_property_get(key, value);
  if (n > 0) return n;
  if (def) { strncpy(value, def, PROPERTY_VALUE_MAX - 1); value[PROPERTY_VALUE_MAX - 1] = 0; } else value[0] = 0;
  return (int)strlen(value);
}
EOF
mkdir -p "$WORK/shim/vndk"
ST=mesa-25.2.8/include/android_stub
cp $ST/cutils/native_handle.h $ST/cutils/compiler.h "$WORK/shim/cutils/"; cp $ST/vndk/hardware_buffer.h "$WORK/shim/vndk/"
cat > "$WORK/shim/cutils/trace.h" <<'EOF'
#pragma once
#define ATRACE_TAG_GRAPHICS (1 << 1)
static inline void atrace_begin(unsigned long long tag, const char* name) { (void)tag; (void)name; }
static inline void atrace_end(unsigned long long tag) { (void)tag; }
EOF
cat > "$WORK/android-arm64.ini" <<EOF
[binaries]
c = ['$TC/clang', '--target=aarch64-linux-android29']
cpp = ['$TC/clang++', '--target=aarch64-linux-android29']
ar = '$TC/llvm-ar'
strip = '$TC/llvm-strip'
llvm-config = '$WORK/tools/llvm-config'
pkg-config = '/bin/false'
[built-in options]
c_args = ['-I$WORK/shim', '-DMESA_ANDROID_AS_LINUX']
cpp_args = ['-I$WORK/shim', '-DMESA_ANDROID_AS_LINUX']
cpp_link_args = ['-static-libstdc++', '-llog']
c_link_args = ['-static-libstdc++', '-llog']
[host_machine]
system = 'android'
cpu_family = 'aarch64'
cpu = 'armv8-a'
endian = 'little'
EOF

# 3. Mesa: только lavapipe, без окон (вывод кадра делает движок), без libdrm
cd mesa-25.2.8
sed -i "s/'sunos', 'android', /'sunos', /" meson.build
# lavapipe собирается как обычный Linux-драйвер на bionic: без AHardwareBuffer и прочих внутренних API платформы
sed -i 's/^#if defined(__ANDROID__)$/#if defined(__ANDROID__) \&\& !defined(MESA_ANDROID_AS_LINUX)/' src/util/detect_os.h
python3 - <<'PYEOF'
import re
def ed(p, f):
    s = open(p).read(); t = f(s)
    if t != s: open(p, 'w').write(t)
# анонимная память: memfd системным вызовом (в API 29 нет обёртки memfd_create)
ed('src/util/anon_file.c', lambda s: s.replace('#elif DETECT_OS_ANDROID\n', '#elif DETECT_OS_ANDROID || defined(__ANDROID__)\n')
   .replace('|| defined(HAVE_MKOSTEMP) || DETECT_OS_ANDROID)', '|| defined(HAVE_MKOSTEMP) || DETECT_OS_ANDROID || defined(__ANDROID__))'))
# llvmpipe: без общей кучи на memfd (приложениям Android 10 memfd может быть запрещён) — обычная выровненная память
for f in ['src/gallium/drivers/llvmpipe/lp_screen.c', 'src/gallium/drivers/llvmpipe/lp_texture.c', 'src/gallium/drivers/llvmpipe/lp_screen.h']:
    ed(f, lambda s: re.sub(r'(?m)^#if DETECT_OS_LINUX$', '#if DETECT_OS_LINUX && !defined(__ANDROID__)', s))
# lavapipe: разреженные ресурсы (sparse) держатся на той куче — выключить
def lvp(s):
    if 'LVP_SPARSE' in s: return s
    s = s.replace('#include "lvp_private.h"', '#include "lvp_private.h"\n#if DETECT_OS_LINUX && !defined(__ANDROID__)\n#define LVP_SPARSE 1\n#else\n#define LVP_SPARSE 0\n#endif', 1)
    s = re.sub(r'(\.(sparse\w+|shaderResourceResidency)\s*=\s*)DETECT_OS_LINUX,', r'\1LVP_SPARSE,', s)
    return s.replace('(DETECT_OS_LINUX ? VK_QUEUE_SPARSE_BINDING_BIT : 0)', '(LVP_SPARSE ? VK_QUEUE_SPARSE_BINDING_BIT : 0)')
ed('src/gallium/frontends/lavapipe/lvp_device.c', lvp)
# модификатор формата без libdrm
ed('src/gallium/frontends/lavapipe/lvp_formats.c', lambda s: s if 'define DRM_FORMAT_MOD_LINEAR' in s else
   s.replace('#include "vk_enum_defines.h"\n', '#include "vk_enum_defines.h"\n#ifndef DRM_FORMAT_MOD_LINEAR\n#define DRM_FORMAT_MOD_LINEAR 0ULL\n#endif\n', 1))
PYEOF
meson setup --wipe "$WORK/mesa-build" --cross-file "$WORK/android-arm64.ini" --buildtype=release -Db_ndebug=true -Dcpp_rtti=false \
  -Dplatforms= -Dvulkan-drivers=swrast -Dgallium-drivers=llvmpipe -Dllvm=enabled -Dshared-llvm=disabled \
  -Dopengl=false -Dgles1=disabled -Dgles2=disabled -Degl=disabled -Dglx=disabled -Dgbm=disabled -Dxmlconfig=disabled \
  -Dzstd=disabled -Dzlib=disabled -Dexpat=disabled -Dvalgrind=disabled -Dlibunwind=disabled -Dlmsensors=disabled \
  -Dbuild-tests=false -Dshader-cache=disabled -Dvulkan-layers=[] -Dtools=[] -Dgallium-va=disabled -Dgallium-vdpau=disabled \
  -Dgallium-extra-hud=false -Dandroid-libbacktrace=disabled -Dperfetto=false
ninja -C "$WORK/mesa-build" src/gallium/targets/lavapipe/libvulkan_lvp.so
# перелинковка: символы LLVM и libc++ скрыты (лишнее выкидывается, 55 → 44 МБ), страницы 16 КБ (Android 15+)
L=$(cd "$WORK/llvm-android/lib" && ls libLLVM*.a | tr '\n' ':')libc++_static.a:libc++abi.a
cd "$WORK/mesa-build"
eval "$(ninja -t commands src/gallium/targets/lavapipe/libvulkan_lvp.so | tail -1) -Wl,--exclude-libs,$L -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384 -Wl,--icf=all"
$TC/llvm-strip --strip-unneeded -o "$WORK/libvulkan_lvp.so" "$WORK/mesa-build/src/gallium/targets/lavapipe/libvulkan_lvp.so"
echo "готово: $WORK/libvulkan_lvp.so"
