sdl = {
  source = path.join(dependencies.basePath, "SDL"),
}

function sdl.import()
  links({ "sdl", "setupapi", "winmm", "imm32", "version", "cfgmgr32" })
  sdl.includes()
end

function sdl.includes()
  includedirs({
    path.join(sdl.source, "include"),
  })
end

function sdl.project()
  project("sdl")
  language("C")
  cppdialect("C++17")

  sdl.includes()
  includedirs({
    path.join(sdl.source, "include/build_config"),
    path.join(sdl.source, "src"),
    path.join(sdl.source, "src/video/khronos"),
  })

  files({
    path.join(sdl.source, "src/**.c"),
    path.join(sdl.source, "src/**/windows/*.cpp"),
    path.join(sdl.source, "src/joystick/gdk/*.cpp"),
  })
  -- Code for other systems, and SDL's own test helpers.
  removefiles({
    path.join(sdl.source, "src/test/**"),
    path.join(sdl.source, "src/**/android/**"),
    path.join(sdl.source, "src/**/cocoa/**"),
    path.join(sdl.source, "src/**/emscripten/**"),
    path.join(sdl.source, "src/**/haiku/**"),
    path.join(sdl.source, "src/**/linux/**"),
    path.join(sdl.source, "src/**/unix/**"),
    path.join(sdl.source, "src/**/x11/**"),
    path.join(sdl.source, "src/**/wayland/**"),
    path.join(sdl.source, "src/**/kmsdrm/**"),
    path.join(sdl.source, "src/**/n3ds/**"),
    path.join(sdl.source, "src/**/ngage/**"),
    path.join(sdl.source, "src/**/ps2/**"),
    path.join(sdl.source, "src/**/psp/**"),
    path.join(sdl.source, "src/**/vita/**"),
    path.join(sdl.source, "src/**/riscos/**"),
    path.join(sdl.source, "src/**/openvr/**"),
    path.join(sdl.source, "src/**/uikit/**"),
    path.join(sdl.source, "src/**/darwin/**"),
    path.join(sdl.source, "src/**/macos/**"),
    path.join(sdl.source, "src/**/ios/**"),
    path.join(sdl.source, "src/**/apple/**"),
    path.join(sdl.source, "src/core/gdk/**"),
    path.join(sdl.source, "src/core/windows/pch_cpp.cpp"),
    path.join(sdl.source, "src/**/gdk/*.c"),
    path.join(sdl.source, "src/**/freebsd/**"),
    path.join(sdl.source, "src/**/openbsd/**"),
    path.join(sdl.source, "src/**/bsd/**"),
    path.join(sdl.source, "src/**/pthread/**"),
    path.join(sdl.source, "src/**/posix/**"),
    path.join(sdl.source, "src/**/pipewire/**"),
    path.join(sdl.source, "src/**/pulseaudio/**"),
    path.join(sdl.source, "src/**/alsa/**"),
    path.join(sdl.source, "src/**/jack/**"),
    path.join(sdl.source, "src/**/sndio/**"),
    path.join(sdl.source, "src/**/netbsd/**"),
    path.join(sdl.source, "src/**/aaudio/**"),
    path.join(sdl.source, "src/**/openslES/**"),
    path.join(sdl.source, "src/**/coreaudio/**"),
    path.join(sdl.source, "src/**/qnx/**"),
    path.join(sdl.source, "src/**/vivante/**"),
    path.join(sdl.source, "src/**/dos/**"),
    path.join(sdl.source, "src/hidapi/libusb/**"),
    path.join(sdl.source, "src/hidapi/linux/**"),
    path.join(sdl.source, "src/hidapi/mac/**"),
    path.join(sdl.source, "src/hidapi/ios/**"),
    path.join(sdl.source, "src/hidapi/android/**"),
    path.join(sdl.source, "src/hidapi/testgui/**"),
    path.join(sdl.source, "src/hidapi/hidtest/**"),
    -- Windows has its own; only the generic conditions and locks are used.
    path.join(sdl.source, "src/thread/generic/SDL_sysmutex.c"),
    path.join(sdl.source, "src/thread/generic/SDL_syssem.c"),
    path.join(sdl.source, "src/thread/generic/SDL_systhread.c"),
    path.join(sdl.source, "src/thread/generic/SDL_systls.c"),
    -- Included by SDL_hidapi.c itself.
    path.join(sdl.source, "src/hidapi/windows/**"),
  })

  defines({
    "HAVE_LIBC=1",
    "_CRT_SECURE_NO_WARNINGS",
    -- Only TrapShack's own copy of SDL may run inside it.
    "DYNAPI_NEEDS_DLOPEN",
  })

  warnings("Off")
  -- Optimized on its own: in the whole-program pass it makes linking take
  -- the better part of an hour.
  buildoptions({ "-fno-lto", "-fno-virtual-function-elimination", "-fno-whole-program-vtables" })
  kind("StaticLib")
end

table.insert(dependencies, sdl)
