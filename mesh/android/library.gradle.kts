plugins { alias(libs.plugins.android.library) }
repositories {
    google()
    mavenCentral()
}
android {
    namespace = "cn.crossdesk.mobile"
    compileSdk = providers.gradleProperty("androidCompileSdk").get().toInt()
    defaultConfig { minSdk = 26 }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
