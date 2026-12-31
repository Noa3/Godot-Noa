using System;
using Godot;

// Writes PlayerPrefs from OnDestroy / OnDisable / OnApplicationQuit while the game quits, then (second run) reads them back.
//   PREFS_PHASE=write (default) | verify
//   PREFS_QUIT=tree (SceneTree.Quit) | app (UnityEngine.Application.Quit) | close (the window's close request)
//   PREFS_CASE=scripts (default: the three scripts above) | late-set (a plain SetInt in the last frame, then quit at once) |
//              after-quit (Application.Quit() first, SetInt right after it; use with PREFS_QUIT=app)
public partial class Main : Node3D
{
    int frame;
    string Env(string name, string def) { var v = System.Environment.GetEnvironmentVariable(name); return string.IsNullOrEmpty(v) ? def : v; }

    public override void _Ready()
    {
        UnityEngine.UnityRuntime.EnsureStarted(GetTree());
        UnityEngine.UnityScripts.Hook(GetTree());
        if (Env("PREFS_PHASE", "write") == "verify")
        {
            GD.Print("PREFS on_destroy=" + UnityEngine.PlayerPrefs.GetInt("on_destroy", -1)
                + " on_destroy_text=" + UnityEngine.PlayerPrefs.GetString("on_destroy_text", "-")
                + " on_disable=" + UnityEngine.PlayerPrefs.GetInt("on_disable", -1)
                + " on_quit=" + UnityEngine.PlayerPrefs.GetInt("on_quit", -1)
                + " late=" + UnityEngine.PlayerPrefs.GetInt("late", -1));
            GD.Print("DONE");
            GetTree().Quit();
        }
    }

    public override void _Process(double delta)
    {
        if (Env("PREFS_PHASE", "write") == "verify") return;
        frame++;
        if (frame == 3)
        {
            // The way an imported scene carries its scripts: one UnityBehaviourHost child per script.
            var n = new Node3D { Name = "Saver" };
            foreach (var script in new[] { "PrefsOnDestroy", "PrefsOnDisable", "PrefsOnApplicationQuit" })
                n.AddChild(new UnityEngine.UnityBehaviourHost { Name = script, ScriptName = script });
            AddChild(n);
        }
        else if (frame == 20)
        {
            var what = Env("PREFS_CASE", "scripts");
            if (what == "late-set") UnityEngine.PlayerPrefs.SetInt("late", 21);
            GD.Print("DONE");
            // "after-quit": the game asks to quit and still sets a value later in the same frame.
            switch (Env("PREFS_QUIT", "tree"))
            {
                case "app": UnityEngine.Application.Quit(); if (what == "after-quit") UnityEngine.PlayerPrefs.SetInt("late", 21); break;
                case "close":
                    GetTree().Root.PropagateNotification((int)NotificationWMCloseRequest);
                    GetTree().Root.EmitSignal(Window.SignalName.CloseRequested);
                    break;
                default: GetTree().Quit(); break;
            }
        }
    }
}
