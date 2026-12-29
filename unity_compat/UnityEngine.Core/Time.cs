namespace UnityEngine
{
    // The host (Godot layer) updates these values each frame via the Internal* members.
    public static class Time
    {
        public static float time { get; private set; }
        public static float deltaTime { get; private set; }
        public static float unscaledDeltaTime { get; private set; }
        public static float unscaledTime { get; private set; }
        public static float fixedDeltaTime { get; set; } = 0.02f;
        public static float timeScale { get; set; } = 1f;
        public static int frameCount { get; private set; }
        public static float maximumDeltaTime { get; set; } = 0.3333333f;
        public static float maximumParticleDeltaTime { get; set; } = 0.03f;
        public static float smoothDeltaTime => deltaTime;
        public static float realtimeSinceStartup => unscaledTime;
        public static float timeSinceLevelLoad => time - levelStart;
        public static int captureFramerate { get; set; }
        public static bool inFixedTimeStep => false;
        public static float fixedTime { get; internal set; }
        public static float fixedUnscaledTime => fixedTime;
        static float levelStart;
        // Called by the scene loader: timeSinceLevelLoad starts from zero again.
        public static void InternalLevelLoaded() => levelStart = time;

        public static void InternalBeginFrame(float rawDelta)
        {
            unscaledDeltaTime = rawDelta;
            deltaTime = rawDelta * timeScale;
            unscaledTime += rawDelta;
            time += deltaTime;
            frameCount++;
        }
    }
}
