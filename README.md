# libjsc.so of Orion Arcade for Android

Orion Arcade for Android runs web games with JavaScriptCore, the JavaScript engine of [WebKit](https://webkit.org). It is in the app as a library of its own, `lib/arm64-v8a/libjsc.so`. This is its source code and how to build it, as the GNU LGPL asks.

| | |
|---|---|
| WebKit, as the Bun project builds it | https://github.com/oven-sh/WebKit, revision `defbcd8b8ddbc3706eee8e9dc21931e977ce09b9` |
| `JscHost.cpp`, `Zstd.h` | What that build takes from the program around it: memory, SHA-1, and the language data |
| `jsc.cmake` | How the app links the library |

The app uses WebKit without changes.

## Build

You need the Android SDK with an NDK (made with 28.2.13676358) and CMake, on macOS or Linux.

```bash
./build.sh
```

It downloads the WebKit libraries (493 MB) and leaves `out/libjsc.so`.

To change WebKit itself, build that revision for Android arm64 as its repository explains, and pass the folder with `libJavaScriptCore.a`, `libWTF.a`, `libbmalloc.a` and the three of ICU:

```bash
WEBKIT_LIBS=/path/to/lib ./build.sh
```

## Use it in the app

Android only installs signed apps, so the changed app carries your signature. It cannot replace the one from the store: remove that one first, and **its saved games go with it**.

With `app.apk`, an APK of the app that contains `lib/arm64-v8a/libjsc.so`, and `zipalign` and `apksigner` from the SDK build tools:

```bash
mkdir -p lib/arm64-v8a && cp out/libjsc.so lib/arm64-v8a/
zip -0 app.apk lib/arm64-v8a/libjsc.so
zipalign -P 16 -f 4 app.apk changed.apk
apksigner sign --ks your.keystore changed.apk
adb install changed.apk
```

If the store gave the app in several APKs, sign all of them with the same key and install them with `adb install-multiple`.

## License

`JscHost.cpp`, `Zstd.h`, `jsc.cmake` and the build files: GNU Lesser General Public License, version 2.1 or later. See [LICENSE](LICENSE).

WebKit has parts under BSD licenses and parts under the GNU LGPL, and ICU is under the Unicode license. Their texts are in their repositories and in the app, in **Profile → Licenses**.
