"""Use Poco's pinned DXVK and method generator with OHOS windows and Vulkan."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import types

root = Path(__file__).resolve().parents[2]
poco = root.parent / 'reference-projects/ori-android-poco'
work = root / '.local/ori/windows'
sdk = Path(os.environ.get('DEVECO_SDK_HOME', '/Applications/DevEco-Studio.app/Contents/sdk'))
llvm = sdk / 'default/openharmony/native/llvm/bin'
port = work / 'port'
repo = work / 'dxvk-native'
if subprocess.check_output(['git','-C', repo, 'rev-parse','HEAD'], text=True).strip() != 'c8dc91fabd00cac11d697ccf07426e798393cd40':
    sys.exit('DXVK revision mismatch')
tools = port / 'tools'
tools.mkdir(parents=True, exist_ok=True)
local = port / '.local'
local.mkdir(exist_ok=True)
if not (local / 'dxvk-native').exists():
    (local / 'dxvk-native').symlink_to(repo)
for f in ['dx_methods.py', 'prepare_dx.py', 'mobile_bindings.py', 'mobile_stream0.py']:
    shutil.copy(poco/'tools'/f, tools/f)
android = port / 'android'
shutil.copytree(poco / 'android', android, dirs_exist_ok=True)
sys.path.insert(0, str(tools))
build = sys.modules['build'] = types.ModuleType('build')
build.ROOT, build.LOCAL, build.OUT, build.BIN = port, work, port/'build', llvm

# The window and device come from the OHOS session. Use the SDK's vulkan_core.h.
guest = android / "dx_guest.cpp"
guest.write_text(guest.read_text().replace("extern std::mutex dxCreationLock;", "std::mutex dxCreationLock;"))
guest.write_text(guest.read_text().replace('    } catch(...) {\n        return E_FAIL;', """
    } catch(const std::exception &e) {
        fprintf(stderr,"DXVK exception %u/%u %s\\n",kind,slot,e.what());
        return E_FAIL;
    } catch(...) {
        fprintf(stderr,"DXVK unknown exception %u/%u\\n",kind,slot);
        return E_FAIL;"""))
wsi = android / 'android_wsi.cpp'
s = wsi.read_text().replace('#include <android/native_window.h>', '''#include <native_window/external_window.h>
static int dimension(OHNativeWindow *w, bool width) {
    int32_t x=0, y=0;
    OH_NativeWindow_NativeWindowHandleOpt(w,GET_BUFFER_GEOMETRY,&y,&x);
    return width?x:y;
}
static int geometry(OHNativeWindow *w, int x, int y, int) {
    return OH_NativeWindow_NativeWindowHandleOpt(w,SET_BUFFER_GEOMETRY,x,y);
}''')
s = s.replace('ANativeWindow_getWidth(window(w))','dimension(window(w),true)').replace(
    'ANativeWindow_getHeight(window(w))','dimension(window(w),false)')
s = s.replace('ANativeWindow_setBuffersGeometry','geometry').replace('ANativeWindow','OHNativeWindow')
s = s.replace('Android WSI','OHOS WSI').replace('VK_KHR_android_surface','VK_OHOS_surface')
s = s.replace('vulkan_android.h','vulkan_ohos.h').replace('VkAndroidSurfaceCreateInfoKHR','VkSurfaceCreateInfoOHOS')
s = s.replace('VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR','VK_STRUCTURE_TYPE_SURFACE_CREATE_INFO_OHOS')
# DXVK bundles its own Vulkan header. Use the extension value from the current SDK.
core = (llvm / '../../sysroot/usr/include/vulkan/vulkan_core.h').read_text()
stype = re.search(r'VK_STRUCTURE_TYPE_SURFACE_CREATE_INFO_OHOS\s*=\s*(\d+)', core)[1]
s = s.replace('VK_STRUCTURE_TYPE_SURFACE_CREATE_INFO_OHOS', f'static_cast<VkStructureType>({stype})')
wsi.write_text(s.replace('vkCreateAndroidSurfaceKHR','vkCreateSurfaceOHOS'))
gen = port/'build/dx-android/gen'
(gen/'android').mkdir(parents=True, exist_ok=True)
(gen/'android/log.h').write_text('''#pragma once
#include <stdio.h>
#define __android_log_print(l,t,f,...) fprintf(stderr,t " " f "\\n", ##__VA_ARGS__)
''')
script = poco/'tools/dx_android.py'
s = script.read_text().replace('"--target=aarch64-linux-android28",','').replace('DXVK_WSI_ANDROID','DXVK_WSI_OHOS')
s = s.replace('BIN/"clang++.exe"', 'BIN/"aarch64-unknown-linux-ohos-clang++"').replace(
    'BIN/"clang.exe"', 'BIN/"aarch64-unknown-linux-ohos-clang"')
s = s.replace('LOCAL/"android-ndk-r27d/shader-tools/windows-x86_64/glslc.exe"', '"glslangValidator","-V","--quiet"')
s = s.replace('files.add(ROOT/"android"/"dx_present.cpp")','')
s = s.replace('"-llog","-landroid"', '"-lnative_window"').replace('libdxandroid.so','libdxohos.so')
s = s.replace('native-1.9.2b Android', 'native-1.9.2b OHOS')
s = s.replace('--target-env=vulkan1.0', '--target-env","vulkan1.0')
# Maleoon supports transform feedback but not separate geometry streams.
# Use Poco's single-stream lowering only when there is no second stream.
s = s.replace('if "--trial" in sys.argv:', """
import mobile_bindings, mobile_stream0
mobile_bindings.instrument(src,gen,files,flags)
mobile_stream0.instrument(src,gen,files,flags)
if "--trial" in sys.argv:""", 1)
exec(compile(s, str(script), 'exec'))
