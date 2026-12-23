plugins {
    id("fabric-loom") version "1.19.7"
}

group = "net.minecraftserverlauncher"
version = "1.0.0"

base {
    archivesName = "held-light-warmth"
}

repositories {
    mavenCentral()
}

dependencies {
    minecraft("com.mojang:minecraft:1.20.1")
    mappings("net.fabricmc:yarn:1.20.1+build.10:v2")
    modImplementation("net.fabricmc:fabric-loader:0.16.10")
    // Fabric API is already installed on the server (mods/fabric-api-0.92.13+1.20.1.jar),
    // so it is only compiled against and not bundled into this jar.
    modCompileOnly("net.fabricmc.fabric-api:fabric-api:0.92.13+1.20.1")
    // Thermoo 2.3.3 is installed on the server (mods/thermoo-2.3.3.jar, Modrinth SHA-512 verified);
    // only the temperature API is compiled against, the library is not bundled.
    modCompileOnly(files("libs/thermoo-2.3.3.jar"))
}

tasks.withType<JavaCompile>().configureEach {
    options.release = 17
    options.encoding = "UTF-8"
}
