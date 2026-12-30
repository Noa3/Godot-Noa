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
		public static void Log(object message, object context) => Log(message);
		public static void LogWarning(object message, object context) => LogWarning(message);
		public static void LogError(object message, object context) => LogError(message);
		public static void LogWarningFormat(string format, params object[] args) => LogWarning(string.Format(format, args));
		public static void LogErrorFormat(string format, params object[] args) => LogError(string.Format(format, args));
		public static void LogException(Exception exception) => LogError(exception);
		public static void LogException(Exception exception, object context) => LogError(exception);
		public static void DrawLine(Vector3 start, Vector3 end) { }
		public static void DrawLine(Vector3 start, Vector3 end, Color color) { }
		public static void DrawLine(Vector3 start, Vector3 end, Color color, float duration) { }
		public static void DrawLine(Vector3 start, Vector3 end, Color color, float duration, bool depthTest) { }
		public static void DrawRay(Vector3 start, Vector3 dir, Color color, float duration) { }
		public static void DrawRay(Vector3 start, Vector3 dir, Color color, float duration, bool depthTest) { }
		public static void AssertFormat(bool condition, string format, params object[] args) { if (!condition) LogError(string.Format(format, args)); }
		public static void Assert(bool condition, object message, object context) { if (!condition) LogError(message); }
		public static void ClearDeveloperConsole() { }
		public static void Break() { }
		public static void DrawRay(Vector3 start, Vector3 dir) { }
		public static void DrawRay(Vector3 start, Vector3 dir, Color color) { }
		public static bool isDebugBuild => true;
		public static void LogFormat(string format, params object[] args) => Log(string.Format(format, args));
		public static void Assert(bool condition, string message = "Assertion failed")
		{
			if (!condition) LogError(message);
		}
	}
}
