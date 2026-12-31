// The Android app (docs/design/mobile.md): app; the engine's bridge, the picture and the files page are yremote-kit's modules
// (third_party/yremote-kit, which other apps use too); uitest drives the app from outside it. Versions in
// gradle/libs.versions.toml, their checksums in gradle/verification-metadata.xml.
//   tools/build-phone.sh android && (cd apps/android && ./gradlew :app:assembleDebug)
pluginManagement {
    repositories {
        google()
        mavenCentral()
        gradlePluginPortal()
    }
}
dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        mavenCentral()
    }
    versionCatalogs { create("kit") { from(files("../../third_party/yremote-kit/android/kit.versions.toml")) } }
}
rootProject.name = "yremote"
include(":app", ":uitest")
for (m in listOf("engine", "screen", "files")) {
    include(":yremote-$m")
    project(":yremote-$m").projectDir = file("../../third_party/yremote-kit/android/$m")
}
