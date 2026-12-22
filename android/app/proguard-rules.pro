# Names stay: Loom is open source, and a stack trace is worth more than the bytes.
-dontobfuscate

# JNI: the native libraries find these by name.
-keepclasseswithmembers,includedescriptorclasses class codes.noa.arc.** { native <methods>; }
-keep interface codes.noa.arc.player.usb.**Listener { *; }
-keepclassmembers class * implements codes.noa.arc.player.usb.UsbDacNative$LostListener { void onLost(); }

# lazysodium reaches libsodium through JNA, which maps methods and structures by reflection.
-keep class com.sun.jna.** { *; }
-keep class * implements com.sun.jna.** { *; }
-keep class com.goterl.lazysodium.** { *; }
-dontwarn java.awt.**
