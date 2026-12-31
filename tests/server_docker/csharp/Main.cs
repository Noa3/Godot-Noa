using Godot;
using System;
using System.Globalization;

// Test game for tests/server_docker/run_csharp_test.sh. Every line the script checks starts with "TEST".
public partial class Main : Node
{
	public override void _Ready()
	{
		GD.Print($"TEST csharp running=true dedicated={OS.HasFeature("dedicated_server")}");
		GD.Print("TEST dotnet=", System.Environment.Version, " os=", System.Runtime.InteropServices.RuntimeInformation.OSDescription);
		// Culture data: with ICU the comparison below is culture aware, with invariant globalization it is ordinal.
		GD.Print("TEST culture=", CultureInfo.CurrentCulture.Name == "" ? "invariant" : CultureInfo.CurrentCulture.Name,
			" icu=", string.Compare("a", "A", new CultureInfo("de-DE"), CompareOptions.IgnoreCase) == 0);
		var runtime = Engine.GetSingleton("ServerRuntime");
		GD.Print("TEST serverruntime=", runtime.Call("is_running"));
		GD.Print("TEST max_players=", runtime.Call("get_option", "max_players", 16));
	}

	public override void _Notification(int what)
	{
		if (what == NotificationWMCloseRequest)
		{
			GD.Print("TEST close_request");
		}
	}
}
