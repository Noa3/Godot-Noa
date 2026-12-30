using System.Collections.Generic;
using System.Threading.Tasks;
using Godot;
using UnityEngine.Rendering.Universal;

// Drives UniversalAdditionalCameraData.cameraStack the way a Unity script does and looks at the CameraStack node it ends up in.
public partial class Main : Node
{
    void Check(string what, bool ok) { GD.Print((ok ? "PASS " : "FAIL ") + what); }

    async Task Frames(int n = 4) { for (int i = 0; i < n; i++) await ToSignal(GetTree(), SceneTree.SignalName.ProcessFrame); }

    // A camera like the importer leaves it: an engine camera node marked as a Unity object, with its Unity data on the node.
    Node MakeCamera(Node parent, string name, bool is3d, bool overlay)
    {
        Node n = is3d ? new Camera3D { Name = name } : new Camera2D { Name = name };
        n.SetMeta("unity_go", true);
        var info = new Godot.Collections.Dictionary { { "overlay", overlay }, { "clear_depth", true }, { "render_shadows", true }, { "culling_mask", 1 } };
        n.SetMeta("unity_camera", info);
        parent.AddChild(n);
        return n;
    }

    static UnityEngine.Camera CamOf(Node n) => UnityEngine.GameObject.FromNode(n).GetComponent<UnityEngine.Camera>();
    static UniversalAdditionalCameraData DataOf(Node n) => UnityEngine.GameObject.FromNode(n).GetComponent<UniversalAdditionalCameraData>();
    static Node StackOf(Node cam) { foreach (var c in cam.GetChildren()) if (c.GetClass() == "CameraStack") return c; return null; }
    // The camera node an overlay of the engine stack stands for (get_overlay_camera is the mirror camera inside the overlay's viewport).
    static Node SourceOf(Node stack, int i)
    {
        var overlays = stack.Get("overlays").AsGodotArray();
        return stack.GetNodeOrNull(overlays[i].As<Resource>().Get("camera").AsNodePath());
    }
    static int Count(Node stack) => stack == null ? -1 : stack.Call("get_overlay_count").AsInt32();

    async Task Lifecycle(bool is3d)
    {
        string k = is3d ? "3D " : "2D ";
        var scene = new Node { Name = k + "scene" };
        AddChild(scene);
        var baseNode = MakeCamera(scene, "Base", is3d, false);
        var a = MakeCamera(scene, "A", is3d, true);
        var b = MakeCamera(scene, "B", is3d, true);
        var data = DataOf(baseNode);
        Check(k + "the base camera has data, no stack yet, no node", data != null && data.cameraStack.Count == 0 && StackOf(baseNode) == null);
        Check(k + "an overlay camera knows it is an overlay", DataOf(a).renderType == CameraRenderType.Overlay && data.renderType == CameraRenderType.Base);

        data.cameraStack.Add(CamOf(a));
        await Frames();
        var stack = StackOf(baseNode);
        Check(k + "adding a camera creates the CameraStack node", stack != null && Count(stack) == 1);
        Check(k + "the overlay is drawn (own viewport)", stack != null && stack.Call("is_overlay_active", 0).AsBool());

        data.cameraStack.Add(CamOf(b));
        await Frames();
        Check(k + "a second camera is a second overlay, in order", Count(stack) == 2 && SourceOf(stack, 0) == a && SourceOf(stack, 1) == b);

        data.cameraStack.Remove(CamOf(a));
        await Frames();
        Check(k + "removing the first leaves the second", Count(stack) == 1 && SourceOf(stack, 0) == b);

        CamOf(b).enabled = false;
        await Frames();
        Check(k + "a disabled camera is out of the stack", StackOf(baseNode) == null || Count(StackOf(baseNode)) == 0);
        CamOf(b).enabled = true;
        await Frames();
        Check(k + "enabled again it is back", StackOf(baseNode) != null && Count(StackOf(baseNode)) == 1);

        data.cameraStack.Clear();
        await Frames();
        Check(k + "clearing the list removes the node a script made", StackOf(baseNode) == null);

        // Destroy an overlay while it is in the stack.
        data.cameraStack.Add(CamOf(a));
        data.cameraStack.Add(CamOf(b));
        await Frames();
        Check(k + "two overlays again", Count(StackOf(baseNode)) == 2);
        UnityEngine.Object.Destroy(UnityEngine.GameObject.FromNode(a));
        await Frames(6);
        var s2 = StackOf(baseNode);
        Check(k + "a destroyed overlay leaves the engine stack, the other stays", s2 != null && Count(s2) == 1 && SourceOf(s2, 0) == b);
        UnityEngine.Object.Destroy(UnityEngine.GameObject.FromNode(b));
        await Frames(6);
        Check(k + "all overlays destroyed: no stack node, nothing throws", StackOf(baseNode) == null);
        Check(k + "the list still holds the destroyed entries, like Unity's", data.cameraStack.Count == 2);

        // A script-made stack on a base that is destroyed with its overlay alive.
        var c = MakeCamera(scene, "C", is3d, true);
        data.cameraStack.Clear();
        data.cameraStack.Add(CamOf(c));
        await Frames();
        Check(k + "an overlay again", Count(StackOf(baseNode)) == 1);
        UnityEngine.Object.Destroy(UnityEngine.GameObject.FromNode(baseNode));
        await Frames(6);
        Check(k + "destroying the base camera takes its stack with it, the overlay camera stays", !IsInstanceValid(baseNode) && IsInstanceValid(c));
        scene.QueueFree();
        await Frames();
    }

    // The stack the importer built is the starting list of the data.
    async Task ImporterStack(bool is3d)
    {
        string k = is3d ? "3D " : "2D ";
        var scene = new Node { Name = k + "imported" };
        AddChild(scene);
        var baseNode = MakeCamera(scene, "Base", is3d, false);
        var o = MakeCamera(scene, "Overlay", is3d, true);
        var stack = (Node)ClassDB.Instantiate("CameraStack").Obj;
        stack.Name = "CameraStack";
        baseNode.AddChild(stack);
        var ov = (Resource)ClassDB.Instantiate("CameraOverlay").Obj;
        ov.Set("camera", stack.GetPathTo(o));
        stack.Set("overlays", new Godot.Collections.Array { ov });
        var data = DataOf(baseNode);
        await Frames();
        Check(k + "the list starts with what the import built", data.cameraStack.Count == 1 && data.cameraStack[0].gameObject.node == o);
        data.cameraStack.Clear();
        await Frames();
        Check(k + "clearing empties the imported stack, its node stays (not made by a script)", StackOf(baseNode) != null && Count(StackOf(baseNode)) == 0);
        data.cameraStack.Add(CamOf(o));
        await Frames();
        Check(k + "adding to the imported node reuses it", GetChildCountOfType(baseNode, "CameraStack") == 1 && Count(StackOf(baseNode)) == 1);
        scene.QueueFree();
        await Frames();
    }

    static int GetChildCountOfType(Node n, string cls) { int c = 0; foreach (var ch in n.GetChildren()) if (ch.GetClass() == cls) c++; return c; }

    // The LactoEscape pattern: an overlay camera that outlives the scene, a script that puts it into the stack of the next scene's base.
    async Task SceneChange(bool is3d)
    {
        string k = is3d ? "3D " : "2D ";
        var persistent = MakeCamera(this, "Persistent overlay", is3d, true);
        var sceneA = new Node { Name = k + "scene A" };
        AddChild(sceneA);
        var baseA = MakeCamera(sceneA, "Base A", is3d, false);
        var dataA = DataOf(baseA);
        dataA.cameraStack.Add(CamOf(persistent));
        await Frames();
        Check(k + "scene A: overlay in the stack", Count(StackOf(baseA)) == 1);

        // Scene change: the script takes its camera out of the old list, the old scene goes, the new base gets the overlay.
        dataA.cameraStack.Remove(CamOf(persistent));
        RemoveChild(sceneA);
        sceneA.QueueFree();
        await Frames(3);
        Check(k + "the overlay camera survives the scene", IsInstanceValid(persistent) && persistent.IsInsideTree());
        var sceneB = new Node { Name = k + "scene B" };
        AddChild(sceneB);
        var baseB = MakeCamera(sceneB, "Base B", is3d, false);
        DataOf(baseB).cameraStack.Add(CamOf(persistent));
        await Frames();
        Check(k + "scene B: the same overlay in the new stack, active", Count(StackOf(baseB)) == 1 && StackOf(baseB).Call("is_overlay_active", 0).AsBool());

        // The scene goes without anyone cleaning the list: no errors, the overlay stays usable.
        RemoveChild(sceneB);
        sceneB.QueueFree();
        await Frames(4);
        var sceneC = new Node { Name = k + "scene C" };
        AddChild(sceneC);
        var baseC = MakeCamera(sceneC, "Base C", is3d, false);
        DataOf(baseC).cameraStack.Add(CamOf(persistent));
        await Frames();
        Check(k + "scene C after an unclean change: stack works", Count(StackOf(baseC)) == 1);
        sceneC.QueueFree();
        persistent.QueueFree();
        await Frames();
    }


    // The arrangement of a real project (structure only): a 3D orthographic overlay camera on a persistent object, a canvas bound to it
    // (meta unity_canvas_camera) with UI parts, a 2D base camera that is replaced with every scene, and a script that finds the overlay
    // by name, adds it to the stack of the current main camera and restores it after a scene change.
    async Task LactoShape()
    {
        const string k = "mixed ";
        var global = new Node3D { Name = "GlobalGameObjects" };
        global.SetMeta("unity_go", true);
        AddChild(global);
        var lacto = new Camera3D { Name = "Lacto Camera", Projection = Camera3D.ProjectionType.Orthogonal, Size = 10, Near = 1, Far = 30, CullMask = 32, Current = false, Position = new Vector3(0, 0, 200) };
        lacto.SetMeta("unity_go", true);
        lacto.SetMeta("unity_camera", new Godot.Collections.Dictionary { { "overlay", true }, { "clear_depth", false }, { "render_shadows", true }, { "culling_mask", 32 }, { "file_id", 4242L } });
        global.AddChild(lacto);
        var canvas = new CanvasLayer { Name = "Portrait Canvas", Layer = 100 };
        canvas.SetMeta("unity_canvas_camera", 4242L);
        global.AddChild(canvas);
        for (int i = 0; i < 5; i++) canvas.AddChild(new ColorRect { Name = "Face " + i, Size = new Vector2(20, 20) });
        UnityEngine.GameObject.DontDestroyOnLoad(UnityEngine.GameObject.FromNode(global));
        await Frames(3);

        // Scene A: 2D main camera, the script adds the overlay by name.
        var sceneA = new Node { Name = "mixed scene A" };
        AddChild(sceneA);
        var baseA = MakeCamera(sceneA, "Main Camera", false, false);
        ((Camera2D)baseA).Zoom = new Vector2(1, 1);
        var found = UnityEngine.GameObject.Find("Lacto Camera");
        Check(k + "the script finds the overlay camera by name", found != null && found.GetComponent<UnityEngine.Camera>() != null);
        var cam = found?.GetComponent<UnityEngine.Camera>();
        var dataA = baseA == null ? null : DataOf(baseA);
        dataA.cameraStack.Add(cam);
        await Frames(4);
        var stackA = StackOf(baseA);
        Check(k + "adding the 3D overlay to the 2D base creates the CameraStack node", stackA != null && Count(stackA) == 1);
        if (stackA != null && Count(stackA) == 1)
        {
            var ov = stackA.Get("overlays").AsGodotArray()[0].As<Resource>();
            var layers = ov.Get("canvas_layers").AsGodotArray();
            Check(k + "the canvas of the camera is handed to the overlay", layers.Count == 1 && stackA.GetNodeOrNull(layers[0].AsNodePath()) == canvas);
            Check(k + "the overlay is active", stackA.Call("is_overlay_active", 0).AsBool());
            Check(k + "the canvas is drawn by the overlay viewport, not by the base", canvas.CustomViewport != null && canvas.CustomViewport != GetViewport());
        }

        // Scene change: the script keeps its list, the new main camera gets the overlay again.
        dataA.cameraStack.Remove(cam);
        RemoveChild(sceneA);
        sceneA.QueueFree();
        await Frames(3);
        Check(k + "after the scene is gone the canvas is back on the main view", canvas.CustomViewport == null || canvas.CustomViewport == GetViewport() || !IsInstanceValid(canvas.CustomViewport));
        var sceneB = new Node { Name = "mixed scene B" };
        AddChild(sceneB);
        var baseB = MakeCamera(sceneB, "Main Camera", false, false);
        DataOf(baseB).cameraStack.Add(UnityEngine.GameObject.Find("Lacto Camera").GetComponent<UnityEngine.Camera>());
        await Frames(4);
        Check(k + "scene B: the overlay is in the new stack", StackOf(baseB) != null && Count(StackOf(baseB)) == 1);
        sceneB.QueueFree();
        await Frames(3);

        // 2D sprites of the Lacto layer far from the origin, kept as world content (not in a canvas), seen by a 3D base camera that does
        // not draw layer 5 (the Lacto Camera is at x 0, y 0 and sees +-10 units around it).
        var sceneC = new Node { Name = "mixed scene C" };
        AddChild(sceneC);
        var baseC = MakeCamera(sceneC, "Main Camera", true, false);
        ((Godot.Collections.Dictionary)baseC.GetMeta("unity_camera"))["culling_mask"] = 1048527;
        ((Camera3D)baseC).CullMask = 1048527;
        ((Camera3D)baseC).MakeCurrent();
        var holder = new Node2D { Name = "PortraitHolder", VisibilityLayer = 33 };
        sceneC.AddChild(holder);
        var part = new Polygon2D { Name = "Face", Polygon = new[] { new Vector2(-50, -50), new Vector2(50, -50), new Vector2(50, 50), new Vector2(-50, 50) }, Color = new Color(1, 0, 0), VisibilityLayer = 32, Position = new Vector2(200, -300) };
        holder.AddChild(part);
        DataOf(baseC).cameraStack.Add(UnityEngine.GameObject.Find("Lacto Camera").GetComponent<UnityEngine.Camera>());
        await Frames(8);
        var stackC = StackOf(baseC);
        Check(k + "3D base: the stack exists", stackC != null && Count(stackC) == 1);
        if (stackC != null && Count(stackC) == 1)
        {
            var ovC = stackC.Get("overlays").AsGodotArray()[0].As<Resource>();
            Check(k + "3D base: the overlay draws the 2D items of layer 5 (draw_canvas_items, mask 32)", ovC.Get("draw_canvas_items").AsBool() && ovC.Get("canvas_cull_mask").AsInt64() == 32);
            Check(k + "3D base: the base view leaves layer 5 out", (uint)stackC.Get("base_canvas_cull_mask").AsInt64() == 0xFFFFFFDFu);
            var info = stackC.Call("get_debug_info").AsGodotDictionary();
            var o0 = info["overlays"].AsGodotArray()[0].AsGodotDictionary();
            Check(k + "3D base: the overlay is active and sees the distant sprite", o0["active"].AsBool() && o0["world_items_matching"].AsInt32() >= 1);
            GD.Print(Json.Stringify(info, "  "));
        }
        // The HUD of a Screen Space - Overlay canvas on Unity layer 5 and a sprite on layer 5, with an overlay camera that has mask 32.
        var hudLayer = new CanvasLayer { Name = "HUD Canvas" };
        sceneC.AddChild(hudLayer);
        var hud = new ColorRect { Name = "HUD", Size = new Vector2(30, 30) };
        hud.SetMeta("unity_go", true);
        hudLayer.AddChild(hud);
        part.SetMeta("unity_go", true);
        UnityEngine.GameObject.FromNode(hud).layer = 5;
        UnityEngine.GameObject.FromNode(part).layer = 5;
        await Frames(4);
        Check(k + "script: the HUD control still reports Unity layer 5", UnityEngine.GameObject.FromNode(hud).layer == 5);
        Check(k + "the HUD control stays on the first render layer, the sprite is on layer 5", hud.VisibilityLayer == 1 && part.VisibilityLayer == 32);
        if (stackC != null && Count(stackC) == 1)
        {
            var info2 = stackC.Call("get_debug_info").AsGodotDictionary();
            var o1 = info2["overlays"].AsGodotArray()[0].AsGodotDictionary();
            uint baseMask = (uint)info2["base_viewport_canvas_cull_mask"].AsInt64();
            uint ovMask = (uint)o1["viewport_canvas_cull_mask"].AsInt64();
            Check(k + "the HUD is drawn by the base view and not by the overlay (exactly once)", (baseMask & hud.VisibilityLayer) != 0 && (ovMask & hud.VisibilityLayer) == 0);
            Check(k + "the layer 5 sprite is drawn by the overlay and not by the base view", (ovMask & part.VisibilityLayer) != 0 && (baseMask & part.VisibilityLayer) == 0);
            // A control of the canvas bound to the overlay camera is filtered by that camera's mask like anything else: layer 5, so the
            // overlay (mask 32) draws it; on the first layer it would be culled by the overlay view.
            var face = (Control)canvas.GetChild(0);
            face.SetMeta("unity_go", true);
            UnityEngine.GameObject.FromNode(face).layer = 5;
            Check(k + "a control of the camera's canvas keeps layer 5 and the overlay view draws it", face.VisibilityLayer == 32 && (ovMask & face.VisibilityLayer) != 0 && UnityEngine.GameObject.FromNode(face).layer == 5);
            bool hudListed = false;
            foreach (var it in o1["world_items"].AsGodotArray()) if (it.AsGodotDictionary()["path"].ToString().EndsWith("/HUD")) hudListed = true;
            Check(k + "the overlay's item list has the sprite and not the HUD", o1["world_items_matching"].AsInt32() >= 1 && !hudListed);
        }
        await Frames(130); // The trace probe (GODOTN_UNITY_TRACE=camerastack) runs 120 frames after a stack was built: it must not throw or log errors.
        sceneC.QueueFree();
        global.QueueFree();
        await Frames(3);
    }

    public override async void _Ready()
    {
        UnityEngine.UnityRuntime.EnsureStarted(GetTree());
        UnityEngine.UnityScripts.Hook(GetTree());
        Check("the camera_stack module is in this build", ClassDB.ClassExists("CameraStack") && ClassDB.ClassExists("CameraOverlay"));
        await Frames(2);
        foreach (var is3d in new[] { false, true })
        {
            await Lifecycle(is3d);
            await ImporterStack(is3d);
            await SceneChange(is3d);
        }
        await LactoShape();
        GD.Print("DONE");
        GetTree().Quit();
    }
}
