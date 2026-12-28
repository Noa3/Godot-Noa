using System.Collections.Generic;

namespace UnityEngine
{
    // Autoload of imported Unity projects: starts the runtime driver and attaches the scripts of every scene that loads.
    public partial class UnityBootstrap : Godot.Node
    {
        public override void _EnterTree()
        {
            UnityRuntime.EnsureStarted(GetTree());
            UnityScripts.Hook(GetTree());
            WarnAboutDisabledStatements();
        }

        // unity_build_scripts.py disables statements that use APIs the compatibility layer does not have so the rest of
        // a script still compiles. Every such place is a warning here (editor Debugger > Errors), with file and lines.
        static bool warned;
        static void WarnAboutDisabledStatements()
        {
            if (warned) return;
            warned = true;
            const string path = "res://unity_disabled_statements.json";
            if (!Godot.FileAccess.FileExists(path)) return;
            using var f = Godot.FileAccess.Open(path, Godot.FileAccess.ModeFlags.Read);
            if (Godot.Json.ParseString(f.GetAsText()).Obj is not Godot.Collections.Dictionary d) return;
            foreach (var key in d.Keys)
            {
                var lines = new List<int>();
                if (d[key].Obj is Godot.Collections.Array arr) foreach (var v in arr) lines.Add((int)System.Convert.ToDouble(v.Obj));
                int i = 0;
                while (i < lines.Count)
                {
                    int j = i;
                    while (j + 1 < lines.Count && lines[j + 1] == lines[j] + 1) j++;
                    string where = lines[i] == lines[j] ? $"{key.Obj}:{lines[i]}" : $"{key.Obj}:{lines[i]}-{lines[j]}";
                    Godot.GD.PushWarning($"{where}: statement disabled by the Unity import because it uses an API GodotN's UnityEngine layer does not have; it does nothing at run time.");
                    i = j + 1;
                }
            }
        }
    }
}
