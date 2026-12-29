plugins {
    id("fabric-loom") version "1.19.7"
}

group = "net.minecraftserverlauncher"
version = "0.1.0"

base {
    archivesName = "offhand-no-place"
}

repositories {
    mavenCentral()
}

dependencies {
    minecraft("com.mojang:minecraft:1.20.1")
    mappings("net.fabricmc:yarn:1.20.1+build.10:v2")
    modImplementation("net.fabricmc:fabric-loader:0.16.10")
    // Only the client screen events are needed; Fabric API is already
    // installed in the launcher instance (mods/fabric-api-0.92.13+1.20.1.jar).
    // modImplementation keeps it on the dev runtime classpath for runClient;
    // it is not bundled into the produced jar.
    modImplementation("net.fabricmc.fabric-api:fabric-api:0.92.13+1.20.1")

    testImplementation(platform("org.junit:junit-bom:5.13.4"))
    testImplementation("org.junit.jupiter:junit-jupiter")
    testRuntimeOnly("org.junit.platform:junit-platform-launcher")
}

// Minecraft 1.20.1 and Fabric Loader 0.16.x need Java 17 at runtime, while
// this Gradle/Loom version runs on Java 25. Pin the project toolchain to 17.
java {
    toolchain {
        languageVersion = JavaLanguageVersion.of(17)
    }
}

tasks.withType<JavaCompile>().configureEach {
    options.release = 17
    options.encoding = "UTF-8"
}

tasks.test {
    useJUnitPlatform()
    testLogging {
        events("passed", "failed", "skipped")
    }
}
