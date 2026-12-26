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
