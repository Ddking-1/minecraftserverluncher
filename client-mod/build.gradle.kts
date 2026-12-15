plugins {
    id("fabric-loom") version "1.19.7"
}

group = "net.minecraftserverlauncher"
version = "0.1.0"

base {
    archivesName = "launcher-join-ticket"
}

repositories {
    mavenCentral()
}

dependencies {
    minecraft("com.mojang:minecraft:1.21.11")
    mappings("net.fabricmc:yarn:1.21.11+build.6:v2")
    modImplementation("net.fabricmc:fabric-loader:0.19.2")
    modImplementation("net.fabricmc.fabric-api:fabric-api:0.141.7+1.21.11")

    testImplementation(platform("org.junit:junit-bom:5.13.4"))
    testImplementation("org.junit.jupiter:junit-jupiter")
    testRuntimeOnly("org.junit.platform:junit-platform-launcher")
}

tasks.test {
    useJUnitPlatform()
    testLogging {
        events("passed", "failed", "skipped")
    }
}

tasks.withType<JavaCompile>().configureEach {
    options.release = 21
    options.encoding = "UTF-8"
}

// The mod carries no Minecraft classes of its own; the pure ticket logic is
// compiled for the test task against the plain JVM.
tasks.withType<Test>().configureEach {
    useJUnitPlatform()
}
