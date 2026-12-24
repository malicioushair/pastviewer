# PastViewer

<p align="center">
  <img src="landing/assets/app-icon.png" width="160" alt="PastViewer logo"/>
</p>

<p align="center">
  <strong>A pocket time machine for the places around you.</strong>
</p>

<p align="center">
  Explore geotagged historical photos on a live map, filter them by year, and recreate the same view with your camera.
</p>

<p align="center">
  <a href="https://apps.apple.com/rs/app/pastviewer/id6761183383">
    <img src="https://developer.apple.com/assets/elements/badges/download-on-the-app-store.svg" alt="Download on the App Store" height="56"/>
  </a>
  <a href="https://play.google.com/store/apps/details?id=org.qtproject.PastViewer">
    <img src="https://play.google.com/intl/en_us/badges/static/images/badges/en_badge_web_generic.png" alt="Get it on Google Play" height="66"/>
  </a>
</p>

<p align="center">
  <a href="#experience">Experience</a> ·
  <a href="#screenshots">Screenshots</a> ·
  <a href="#features">Features</a> ·
  <a href="#developer-setup">Developer Setup</a>
</p>

## Experience

PastViewer turns a walk through a city into a visual archive. Open the map, follow your current position, and discover historical photos from the streets, squares, and buildings nearby.

When a photo catches your eye, open it full screen, inspect the details, then switch into camera mode to line up the past with the present and share the result.

## Screenshots

<p align="center">
  <img src="landing/assets/simulator-01.png" width="260" alt="PastViewer map screen"/>
  <img src="landing/assets/simulator-05.png" width="260" alt="PastViewer photo details screen"/>
</p>

## Features

| Discover | Compare | Tune |
| --- | --- | --- |
| Browse historical photos on an interactive map. | Pinch, pan, and study full-size historical photos before recreating the view. | Filter by timeline, nearby items, and current map area. |
| Follow your location, recenter instantly, and explore clustered markers. | Use camera mode to capture a present-day match and share it from the app. | Replay onboarding tips and reload map items without restarting the app. |

## Built For

- Curious walkers who want to see what stood here before.
- Travelers looking for historical context without leaving the map.
- Local historians and photographers recreating archival viewpoints.
- Mobile-first exploration across Android, iOS, and desktop builds.

The app currently includes translations for English, German, Spanish, French, Italian, Japanese, Korean, Portuguese, Russian, Serbian, and Simplified Chinese.

## PastVu Integration

PastViewer loads map photos from the [PastVu API](https://docs.pastvu.com/dev/api) with `photo.getByBounds`. Each request sends the current viewport as a closed GeoJSON polygon in `[longitude, latitude]` order, with `z` set to `17` and `localWork` enabled. Requests are sent only at map zoom level 9 or higher.

The app reads each photo's `cid`, `geo`, `file`, `title`, `dir`, and `year` fields from `result.photos`. It builds original and thumbnail image URLs on `img.pastvu.com`, then applies timeline and nearby-photo filtering and marker clustering locally. The nearby view searches the photos already loaded for the map area; it does not call `photo.giveNearestPhotos`.

PastViewer keeps up to 1,000 unique photos in memory. The integration currently processes `result.photos` only and does not render server-side clusters returned by `photo.getByBounds`.

## Historical walks

The app selects stops from loaded photos, then calculates the walking-time matrix and route on the device using the Conan Valhalla library. No routing service or routing API key is required. The map background still uses the Stadia Maps key.

For a new area, the app requests byte ranges from the [OpenPlanetData planet archive](https://download.openplanetdata.com/osm/planet/gol/v2/planet-latest.osm.gol). The requested ranges can reveal the approximate area. GeoDesk reads a local subset, libosmium exports a roughly 5 km square to PBF, and Valhalla builds a local graph. The transfer limit is 96 MiB per attempt. PastViewer reuses the closest cached graph within 500 m of the start. Settings lets users choose an app cache limit of 0–2000 MB in 50 MB steps (default 500 MB). The limit currently covers completed walking maps. Least recently used maps are removed first, with no time expiry. At 0 MB maps are removed after routing finishes. Temporary downloads and active builds can use additional space. Street data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright).

The [Valhalla Conan recipe](conan/valhalla/conanfile.py) pins one source revision for routing and graph generation. It applies [walking.patch](conan/valhalla/walking.patch) and builds the walking subset of Mjolnir and Lua into the same static library. The subset omits database, hierarchy, shortcut, transit, bike share, elevation and pedestrian area processing. The package also supplies matching libosmium headers for the PBF exporter. The [GeoDesk Conan recipe](conan/geodesk/conanfile.py) builds GeoDesk and packages the GTL headers used by its public API.

After changing a local recipe or its build files, export the affected recipe again and repeat the Conan install step for each target before configuring CMake. GeoDesk uses LGPLv3. Libosmium uses the Boost Software License. Review distribution and relinking requirements before publishing mobile binaries.

Run the integration tests from the repository root after building PastViewerTests. The live test uses public Belgrade coordinates and downloads data on a cold cache. The archive tests take an uncompressed Valhalla tiles tar covering central Belgrade.

```sh
PASTVIEWER_TEST_DOWNLOAD=1 ctest --test-dir build -R OnDemandBelgradeWalk --output-on-failure
PASTVIEWER_TEST_SERBIA_TILES=/path/to/serbia.tar ctest --test-dir build -R RoutingProviderTest --output-on-failure
```

## Developer Setup

### Requirements

- CMake 3.28 or later
- Qt 6.12.0 or later
- Conan
- C++23-compatible compiler
- Stadia Maps API key
- Sentry DSN

For Android builds, install Android SDK Platform 36, Build Tools 36.0.0, NDK 29.0.14206865, and JDK 21. The app compiles against and targets Android 16 (API 36). The macOS build requires macOS 14.4 or later. For iOS builds, configure a valid Apple team and provisioning profile through CMake options.

### Configure Keys

```bash
-DOSM_API_KEY=your-stadiamaps-api-key
-DSENTRY_DSN=your-sentry-dsn
-DTIP_PRODUCT_IDS="com.example.pastviewer.tip.small;com.example.pastviewer.tip.medium;com.example.pastviewer.tip.large"
```

`TIP_PRODUCT_IDS` is a semicolon-separated list of consumable one-time product IDs. They enable the native StoreKit tip picker on iOS and Google Play tip picker on Android, respectively.

Create a Stadia Maps key at [stadiamaps.com](https://stadiamaps.com/). Use a private or environment-specific Sentry project for `SENTRY_DSN`.

### macOS Build

```bash
pip install conan
conan export conan/geodesk
conan export conan/valhalla
mkdir -p build
cd build

conan install .. --output-folder=. --build=missing \
  -s build_type=Debug -s:h os.version=14.4 \
  -s compiler.cppstd=23

cmake .. \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=14.4 \
  -DCMAKE_PREFIX_PATH=/path/to/Qt/6.12.0/macos \
  -DOSM_API_KEY=your-stadiamaps-api-key \
  -DSENTRY_DSN=your-sentry-dsn

cmake --build . --config Debug
```

### iOS Build

Install Xcode and the Qt iOS Device and macOS host packages. The minimum iOS version is 18. You also need an Apple Developer team, a provisioning profile, and the app bundle identifier you want to sign.

```bash
conan export conan/geodesk
conan export conan/valhalla
mkdir -p build-ios-release
cd build-ios-release

conan install .. --output-folder=. --build=missing \
  --profile:host=../profiles/ios-device \
  --profile:build=default

cmake .. \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/Qt/6.12.0/ios_device/lib/cmake/Qt6/qt.toolchain.cmake \
  -DQT_HOST_PATH=/path/to/Qt/6.12.0/macos \
  -DAPPLE_TEAM_ID=your-apple-team-id \
  -DAPPLE_PROVISION_PROFILE_NAME="Your Provisioning Profile" \
  -DAPPLE_APP_REVERSED_DOMAIN=com.example.pastviewer \
  -DTIP_PRODUCT_IDS="com.example.pastviewer.tip.small;com.example.pastviewer.tip.medium;com.example.pastviewer.tip.large" \
  -DOSM_API_KEY=your-stadiamaps-api-key \
  -DSENTRY_DSN=your-sentry-dsn

cmake --build .
```

Before testing purchases, create matching **Consumable** products in App Store Connect under **Monetization → In-App Purchases**. Give each product a localized display name and price; the app reads both from StoreKit, so prices are never hard-coded. The product IDs in App Store Connect must exactly match `PASTVIEWER_APPLE_TIP_PRODUCT_IDS`. Accept the Paid Apps Agreement and test the flow with an App Store sandbox account or TestFlight before submission.

### Android Build

Install the standard Qt Android ARM64 and matching macOS host kits, with Qt Location, Positioning, Multimedia, and Shader Tools for Android. Use JDK 21.

```bash
export ANDROID_SDK_ROOT="/path/to/Android/sdk"
export ANDROID_NDK_ROOT="${ANDROID_SDK_ROOT}/ndk/29.0.14206865"
export JAVA_HOME="/path/to/jdk-21"

conan export conan/geodesk
conan export conan/valhalla
mkdir -p build-android-release
cd build-android-release

conan install .. --output-folder=. --build=missing \
  -pr:h=../profiles/android-release -pr:b=default \
  -c:h "tools.android:ndk_path=${ANDROID_NDK_ROOT}"

cmake .. \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/Qt/6.12.0/android_arm64_v8a/lib/cmake/Qt6/qt.toolchain.cmake \
  -DANDROID_SDK_ROOT="${ANDROID_SDK_ROOT}" \
  -DANDROID_NDK_ROOT="${ANDROID_NDK_ROOT}" \
  -DANDROID_PLATFORM=android-33 \
  -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON \
  -DQT_HOST_PATH=/path/to/Qt/6.12.0/macos \
  -DTIP_PRODUCT_IDS="com.example.pastviewer.tip.small;com.example.pastviewer.tip.medium;com.example.pastviewer.tip.large" \
  -DOSM_API_KEY=your-stadiamaps-api-key \
  -DSENTRY_DSN=your-sentry-dsn

cmake --build .
```

Build the APK with `cmake --build . --target apk`. Sign it with your development key before installing it:

```bash
adb install -r /path/to/signed-pastviewer.apk
```

VS Code users can also run the project tasks from `.vscode/tasks.json`.
