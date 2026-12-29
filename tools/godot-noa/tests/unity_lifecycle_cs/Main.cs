using System;
using Godot;

public partial class Main : Node3D
{
    int frame;
    int scenario;
    string[] names = { "reparent", "cycle", "destroy-self", "destroy-sibling", "exception", "persist", "clone", "onenable-reparent", "destroy-parent", "stub-like" };

    void Check(string what, bool ok) { GD.Print((ok ? "PASS " : "FAIL ") + what); }

    Node3D Spawn(Node parent, string name, params string[] scripts)
    {
        var n = new Node3D { Name = name };
        var arr = new Godot.Collections.Array();
        int id = 1;
        foreach (var s in scripts)
            arr.Add(new Godot.Collections.Dictionary { { "script", "res://" + s + ".cs" }, { "id", id++ }, { "fields", new Godot.Collections.Dictionary() } });
        if (scripts.Length > 0) n.SetMeta("unity_components", arr);
        parent.AddChild(n);
        return n;
    }

    public override void _Ready()
    {
        UnityEngine.UnityRuntime.EnsureStarted(GetTree());
        UnityEngine.UnityScripts.Hook(GetTree());
    }

    Node3D arena;
    int extraStart;

    // A menu scene that loads a global scene additively, reads the global object, unloads the global scene again.
    void StartExtra()
    {
        var packed = new PackedScene();
        var global = new Node3D { Name = "GlobalRoot" };
        global.SetMeta("unity_components", new Godot.Collections.Array {
            new Godot.Collections.Dictionary { { "script", "res://GlobalMgr.cs" }, { "id", 1 }, { "fields", new Godot.Collections.Dictionary() } } });
        packed.Pack(global);
        global.Free();
        ResourceSaver.Save(packed, "user://globalscene.tscn");
        ProjectSettings.SetSetting("unity_import/build_scenes", new string[] { "user://globalscene.tscn" });
        if (arena != null && IsInstanceValid(arena)) { RemoveChild(arena); arena.QueueFree(); }
        arena = new Node3D { Name = "MenuArena" };
        AddChild(arena);
        Spawn(arena, "Menu", "MenuLoader");
        extraStart = frame;
    }

    void ExtraPhase()
    {
        if (frame - extraStart < 40) return;
        Check("additive: the global object's Awake ran before the menu looked for it", Log.addGotInstance);
        Check("additive: FindObjectOfType and GameObject.Find see the additive scene", Log.addFoundObject && Log.addFoundGo);
        Check("additive: two scenes are loaded", Log.addSceneCount == 2);
        Check("additive: an object that survives scene loads is still found", Log.addPersistFound);
        Check("additive: the unloaded scene is gone", Log.addGoneAfterUnload && Log.addSceneCountAfter == 1);
        GD.Print("DONE");
        GetTree().Quit();
    }

    void Begin()
    {
        if (arena != null && IsInstanceValid(arena) && arena.GetParent() == this) { RemoveChild(arena); arena.QueueFree(); }
        arena = new Node3D { Name = "Arena" + scenario };
        AddChild(arena);
        Log.enabledCount = 0; Log.awakeCount = 0; Log.throwerNormalAwake = 0; Log.cloneCount = 0; Log.afterSurvivor = 0; Log.last = "";
    }

    public override void _Process(double delta)
    {
        frame++;
        if (extraStart > 0) { ExtraPhase(); return; }
        if (frame % 4 != 0) return;           // every scenario gets a few frames
        int s = frame / 4 - 1;
        if (s > 0) EndScenario(s - 1);
        if (s >= names.Length) { StartExtra(); return; }
        scenario = s;
        Begin();
        switch (names[s])
        {
            case "reparent": Spawn(arena, "Target"); Spawn(arena, "Mover", "AwakeReparent"); break;
            case "cycle": { var a = Spawn(arena, "Cyc", "AwakeCycle"); Spawn(a, "Child"); break; }
            case "destroy-self": Spawn(arena, "Doomed", "AwakeDestroySelf"); Spawn(arena, "Other", "Normal"); break;
            case "destroy-sibling": Spawn(arena, "Victim", "VictimScript"); Spawn(arena, "Killer", "AwakeDestroySibling"); break;
            case "exception": Spawn(arena, "Bad", "Thrower", "Normal"); Spawn(arena, "Good", "Normal"); break;
            case "persist": Spawn(arena, "Keeper", "Persist"); break;
            case "clone": Spawn(arena, "Original", "Cloner"); break;
            case "onenable-reparent": { var p = Spawn(arena, "Holder"); Spawn(p, "Hopper", "OnEnableReparent"); break; }
            case "destroy-parent": { var p = Spawn(arena, "Parent"); Spawn(p, "Kid", "DestroyParentFromChild"); Spawn(p, "Kid2", "DestroyParentFromChild"); break; }
            case "stub-like": Spawn(arena, "S", "StubLike"); break;
        }
    }

    void EndScenario(int s)
    {
        switch (names[s])
        {
            case "reparent": Check("reparent: Mover is a child of Target", arena.GetNodeOrNull("Target/Mover") != null); break;
            case "cycle": Check("cycle: the object is still in the tree under its parent", arena.GetNodeOrNull("Cyc/Child") != null && arena.GetNodeOrNull("Cyc").IsInsideTree()); break;
            case "destroy-self": Check("destroy-self: OnEnable still ran once, the object is gone, the other one lives", Log.enabledCount == 1 && arena.GetNodeOrNull("Doomed") == null && Log.throwerNormalAwake == 1); break;
            case "destroy-sibling": Check("destroy-sibling: the victim is gone, killer ran", arena.GetNodeOrNull("Victim") == null && arena.GetNodeOrNull("Killer") != null); break;
            case "exception": Check("exception: the other scripts still ran Awake (2) and the thrower's OnEnable ran", Log.throwerNormalAwake == 2 && Log.enabledCount == 1); break;
            case "persist": Check("persist: the object survives its scene (it now lives below the tree root)", arena.GetParent() == GetTree().Root); break;
            case "clone": Check("clone: Instantiate inside Awake returned an object", Log.cloneCount == 1); break;
            case "onenable-reparent": Check("onenable-reparent: the object moved to the scene root and OnEnable ran", Log.enabledCount == 1 && GetTree().CurrentScene.GetNodeOrNull("Hopper") != null); break;
            case "destroy-parent": Check("destroy-parent: parent is gone and nothing crashed", arena.GetNodeOrNull("Parent") == null); break;
            case "stub-like": Check("stub-like: a null reference is caught and Start still ran", Log.last == "null reference caught" && Log.afterSurvivor == 1); break;
        }
    }
}
