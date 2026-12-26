using System;

namespace UnityEngine
{
    // Output goes through replaceable delegates so the Godot layer can route to GD.Print / GD.PushWarning / GD.PushError.
    public static class Debug
    {
        public static Action<string> LogHandler = Console.WriteLine;
        public static Action<string> WarningHandler = s => Console.WriteLine("WARNING: " + s);
        public static Action<string> ErrorHandler = s => Console.Error.WriteLine("ERROR: " + s);

        public static void Log(object message) => LogHandler?.Invoke(message?.ToString() ?? "null");
        public static void LogWarning(object message) => WarningHandler?.Invoke(message?.ToString() ?? "null");
        public static void LogError(object message) => ErrorHandler?.Invoke(message?.ToString() ?? "null");
        public static void LogFormat(string format, params object[] args) => Log(string.Format(format, args));
        public static void Assert(bool condition, string message = "Assertion failed")
        {
            if (!condition) LogError(message);
        }
    }
}
