# The bridge calls into these by name (src/main/c/jni.c).
-keep class best.yai.yremote.engine.Engine { *; }
-keep interface best.yai.yremote.engine.Engine$Sink { *; }
-keepclassmembers class * implements best.yai.yremote.engine.Engine$Sink { *; }
