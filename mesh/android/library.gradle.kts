plugins { alias(libs.plugins.android.library) }
repositories {
    google()
    mavenCentral()
}
android {
    namespace = "cn.crossdesk.mobile"
    compileSdk = providers.gradleProperty("androidCompileSdk").get().toInt()
    buildFeatures { buildConfig = true }
    defaultConfig {
        minSdk = 26
        buildConfigField("String", "VERSION_NAME", "\"@WUDESK_VERSION@\"")
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
