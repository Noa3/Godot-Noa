using System.Linq;
using System;
using Godot;

public partial class Main : Node3D
{
    int frame;
    int scenario;
    string[] names = { "reparent", "cycle", "destroy-self", "destroy-sibling", "exception", "persist", "clone", "onenable-reparent", "destroy-parent", "stub-like", "light2d", "audio-destroyed", "canvas-space", "animated-fields", "anim-events" };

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
        // LIFECYCLE_MISSING_WRAPPER=<native class>[,<native class>]: the managed side does not know these classes, like a GodotSharp that does
        // not match the engine binary. "InputManager": the wrapper of the engine singleton cannot be created, and its binding has no owner
        // when C# is finalized. "Timer": a native Timer node whose wrapper cannot be created is freed long before shutdown (its entry must go).
        var missing = System.Environment.GetEnvironmentVariable("LIFECYCLE_MISSING_WRAPPER");
        if (!string.IsNullOrEmpty(missing))
        {
            var ctors = typeof(GodotObject).Assembly.GetType("Godot.Constructors");
            var map = (System.Collections.Generic.Dictionary<string, Func<IntPtr, GodotObject>>)ctors.GetField("BuiltInMethodConstructors",
                System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Public).GetValue(null);
            foreach (var cls in missing.Split(','))
                GD.Print("missing wrapper: removed " + cls + " from the constructor table: " + map.Remove(cls));
            if (missing.Contains("InputManager"))
            {
                try { Engine.GetSingleton("InputManager"); } catch (Exception e) { GD.Print("missing wrapper: " + e.GetType().Name + ": " + e.Message); }
            }
            if (missing.Contains("Timer"))
            {
                var holder = new Node { Name = "FreedEarly" };
                var timer = new Godot.Timer { Name = "T" };
                holder.AddChild(timer); timer.Owner = holder;
                var packed = new PackedScene();
                packed.Pack(holder);
                holder.Free();
                var inst = packed.Instantiate();
                AddChild(inst);
                try { GD.Print("missing wrapper: Timer wrapper " + (inst.GetNodeOrNull("T") == null ? "not created" : "created")); }
                catch (Exception e) { GD.Print("missing wrapper: " + e.GetType().Name + ": " + e.Message); }
                inst.QueueFree();
            }
        }
        UnityEngine.UnityRuntime.EnsureStarted(GetTree());
        UnityEngine.UnityScripts.Hook(GetTree());
    }

    // LIFECYCLE_QUIT: tree (default) = SceneTree.Quit, app = UnityEngine.Application.Quit, close = the window's close request
    // (the notification and the signal Window sends for the window manager's close button; quits through auto_accept_quit).
    bool finished;
    void Finish()
    {
        if (finished) return;
        finished = true;
        GD.Print("DONE");
        switch (System.Environment.GetEnvironmentVariable("LIFECYCLE_QUIT"))
        {
            case "app": UnityEngine.Application.Quit(); break;
            case "close":
                GetTree().Root.PropagateNotification((int)NotificationWMCloseRequest);
                GetTree().Root.EmitSignal(Window.SignalName.CloseRequested);
                break;
            default: GetTree().Quit(); break;
        }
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
        StartTable();
        Spawn(arena, "Decl", "DeclProbe");
        Spawn(arena, "Queries", "QueryProbe");
        Spawn(arena, "Invoke", "InvokeProbe");
        var cam = new Camera2D { Name = "Cam", Position = new Vector2(200, -100), Zoom = new Vector2(2, 2) };
        cam.SetMeta("unity_go", true);
        cam.SetMeta("unity_components", new Godot.Collections.Array {
            new Godot.Collections.Dictionary { { "script", "res://CameraProbe.cs" }, { "id", 1 }, { "fields", new Godot.Collections.Dictionary() } } });
        arena.AddChild(cam);
    }

    // One object per converted node type, the way the converter builds them; the probe checks which components Unity code
    // can get from it.
    void StartTable()
    {
        var rows = new (string, Node, string[])[] {
            ("Sprite2D", new Sprite2D(), new[] { "SpriteRenderer" }),
            ("RigidBody2D", new RigidBody2D(), new[] { "Rigidbody2D" }),
            ("Body2D+Sprite", WithChild(new RigidBody2D(), new Sprite2D()), new[] { "SpriteRenderer", "Rigidbody2D" }),
            ("Node2D+Sprite", WithChild(new Node2D(), new Sprite2D()), new[] { "SpriteRenderer" }),
            ("AnimatedSprite2D", new AnimatedSprite2D(), new[] { "SpriteRenderer" }),
            ("NinePatchRect (sliced sprite)", new NinePatchRect(), new[] { "SpriteRenderer" }),
            ("Node2D+AnimatedSprite", WithChild(new Node2D(), new AnimatedSprite2D()), new[] { "SpriteRenderer" }),
            ("Area2D+Rect", Shaped2D(new Area2D(), new RectangleShape2D()), new[] { "Collider2D", "BoxCollider2D" }),
            ("Area2D+Circle", Shaped2D(new Area2D(), new CircleShape2D()), new[] { "Collider2D", "CircleCollider2D" }),
            ("Camera2D", new Camera2D(), new[] { "Camera" }),
            // Not tested here: PointLight2D (the Light2D wrapper comes with its own PR).
            ("AudioStreamPlayer2D", new AudioStreamPlayer2D(), new[] { "AudioSource" }),
            ("CpuParticles2D", new CpuParticles2D(), new[] { "ParticleSystem" }),
            ("AnimationPlayer2D", new AnimationPlayer(), new[] { "Animator" }),
            ("TileMapLayer", new TileMapLayer(), new[] { "Tilemap" }),
            ("MeshInstance3D", new MeshInstance3D(), new[] { "MeshRenderer", "MeshFilter", "Renderer" }),
            ("RigidBody3D", new RigidBody3D(), new[] { "Rigidbody" }),
            ("Camera3D", new Camera3D(), new[] { "Camera" }),
            ("DirectionalLight3D", new DirectionalLight3D(), new[] { "Light" }),
            ("AudioStreamPlayer3D", new AudioStreamPlayer3D(), new[] { "AudioSource" }),
            ("CpuParticles3D", new CpuParticles3D(), new[] { "ParticleSystem" }),
            ("Body3D+Box", Shaped3D(new StaticBody3D(), new BoxShape3D()), new[] { "Collider", "BoxCollider" }),
        };
        foreach (var (name, node, types) in rows)
        {
            if (node is Camera2D table_cam) table_cam.Enabled = false; // The probe camera below is the current one.
            node.Name = name.Replace('+', '_');
            node.SetMeta("unity_go", true);
            node.SetMeta("unity_components", new Godot.Collections.Array {
                new Godot.Collections.Dictionary { { "script", "res://TableProbe.cs" }, { "id", 1 }, { "fields", new Godot.Collections.Dictionary { { "expect", string.Join(",", types) }, { "row", name } } } } });
            arena.AddChild(node);
            if (node is Camera3D table_cam3) table_cam3.ClearCurrent(); // Only the 2D probe camera is current.
        }
    }

    static Node WithChild(Node parent, Node child) { parent.AddChild(child); return parent; }
    static Node Shaped2D(CollisionObject2D body, Shape2D shape) { body.AddChild(new CollisionShape2D { Shape = shape }); return body; }
    static Node Shaped3D(CollisionObject3D body, Shape3D shape) { body.AddChild(new CollisionShape3D { Shape = shape }); return body; }

    UnityEngine.InputSystem.InputActionAsset inAsset;
    int inStarted, inPerformed, inCanceled;
    const string InputJson = @"{""name"":""T"",""maps"":[{""name"":""Player"",""id"":""11111111-1111-1111-1111-111111111111"",""actions"":[
      {""name"":""Move"",""type"":""Value"",""id"":""22222222-2222-2222-2222-222222222222"",""expectedControlType"":""Vector2"",""processors"":"""",""interactions"":""""},
      {""name"":""Jump"",""type"":""Button"",""id"":""33333333-3333-3333-3333-333333333333"",""expectedControlType"":""Button"",""processors"":"""",""interactions"":""""}],
      ""bindings"":[
      {""name"":""WASD"",""id"":""44444444-4444-4444-4444-444444444444"",""path"":""2DVector(mode=2)"",""interactions"":"""",""processors"":"""",""groups"":"""",""action"":""Move"",""isComposite"":true,""isPartOfComposite"":false},
      {""name"":""up"",""id"":""55555555-5555-5555-5555-555555555555"",""path"":""<Keyboard>/w"",""interactions"":"""",""processors"":"""",""groups"":""Keyboard&Mouse"",""action"":""Move"",""isComposite"":false,""isPartOfComposite"":true},
      {""name"":""down"",""id"":""66666666-6666-6666-6666-666666666666"",""path"":""<Keyboard>/s"",""interactions"":"""",""processors"":"""",""groups"":""Keyboard&Mouse"",""action"":""Move"",""isComposite"":false,""isPartOfComposite"":true},
      {""name"":""left"",""id"":""77777777-7777-7777-7777-777777777777"",""path"":""<Keyboard>/a"",""interactions"":"""",""processors"":"""",""groups"":""Keyboard&Mouse"",""action"":""Move"",""isComposite"":false,""isPartOfComposite"":true},
      {""name"":""right"",""id"":""88888888-8888-8888-8888-888888888888"",""path"":""<Keyboard>/d"",""interactions"":"""",""processors"":"""",""groups"":""Keyboard&Mouse"",""action"":""Move"",""isComposite"":false,""isPartOfComposite"":true},
      {""name"":"""",""id"":""99999999-9999-9999-9999-999999999999"",""path"":""<Keyboard>/space"",""interactions"":"""",""processors"":"""",""groups"":""Keyboard&Mouse"",""action"":""Jump"",""isComposite"":false,""isPartOfComposite"":false}]}],
      ""controlSchemes"":[{""name"":""Keyboard&Mouse"",""bindingGroup"":""Keyboard&Mouse"",""devices"":[{""devicePath"":""<Keyboard>"",""isOptional"":false,""isOR"":false}]}]}";
    static void Key(Godot.Key k, bool down) => Godot.Input.ParseInputEvent(new InputEventKey { Keycode = k, PhysicalKeycode = k, Pressed = down });

    StaticBody2D clickBody; Sprite2D maskedSprite;
    void MouseTo(Vector2 p) { UnityEngine.UnityMouseMessages.TestWorldPoint2D = p; }
    void MouseButton(bool down) { UnityEngine.UnityMouseMessages.TestButton = down; }

    void InputStep(int f)
    {
        if (f == 1)
        {
            inAsset = UnityEngine.InputSystem.InputActionAsset.FromJson(InputJson);
            var move = inAsset.FindAction("Player/Move", true);
            move.started += c => inStarted++; move.performed += c => inPerformed++; move.canceled += c => inCanceled++;
            inAsset.FindActionMap("Player", true).Enable();
            Check("input: the asset reads maps, actions, bindings and the control scheme", inAsset.actionMaps.Count == 1 && move.bindings.Count == 5 && inAsset.FindControlSchemeIndex("Keyboard&Mouse") == 0);
        }
        else if (f == 2)
        {
            var body = new StaticBody2D { Name = "Clickable", Position = new Vector2(200, 200) };
            body.SetMeta("unity_go", true);
            body.AddChild(new CollisionShape2D { Shape = new RectangleShape2D { Size = new Vector2(40, 40) } });
            body.SetMeta("unity_components", new Godot.Collections.Array {
                new Godot.Collections.Dictionary { { "script", "res://MouseProbe.cs" }, { "id", 1 }, { "fields", new Godot.Collections.Dictionary() } } });
            AddChild(body); clickBody = body;
            var maskSprite = new Sprite2D { Name = "MaskSprite", Visible = false, Texture = ImageTexture.CreateFromImage(Image.CreateEmpty(8, 8, false, Image.Format.Rgba8)) };
            maskSprite.SetMeta("unity_sprite_mask", new Godot.Collections.Dictionary { { "alpha_cutoff", 0.4 }, { "enabled", true } });
            AddChild(maskSprite);
            maskedSprite = new Sprite2D { Name = "MaskedSprite", Material = new ShaderMaterial { Shader = new Shader { Code = "shader_type canvas_item;\nuniform sampler2D mask_tex;\nuniform bool mask_ready = false;\nuniform float cutoff = 0.2;\nvoid fragment() { COLOR.a *= mask_ready ? 1.0 : 0.0; }" } } };
            maskedSprite.SetMeta("unity_mask_interaction", 1);
            AddChild(maskedSprite);
            foreach (var sc in new[] { "QuitProbe", "CoProbe" })
            {
                var q = new Node3D { Name = sc };
                q.SetMeta("unity_components", new Godot.Collections.Array {
                    new Godot.Collections.Dictionary { { "script", "res://" + sc + ".cs" }, { "id", 1 }, { "fields", new Godot.Collections.Dictionary() } } });
                AddChild(q);
            }
        }
        else if (f == 4) MouseTo(clickBody.GlobalPosition);
        else if (f == 12) MouseButton(true);
        else if (f == 14) MouseButton(false);
        else if (f == 17) MouseTo(clickBody.GlobalPosition + new Vector2(300, 300));
        else if (f == 3) Key(Godot.Key.W, true);
        else if (f == 7)
        {
            var move = inAsset.FindAction("Move");
            var v = move.ReadValue<UnityEngine.Vector2>();
            Check("input: W reads (0,1) through the 2DVector composite", Mathf.IsEqualApprox(v.y, 1f) && Mathf.IsEqualApprox(v.x, 0f));
            Check("input: started and performed fired once, nothing cancelled yet", inStarted == 1 && inPerformed >= 1 && inCanceled == 0 && move.IsPressed());
            Key(Godot.Key.W, false);
        }
        else if (f == 11)
        {
            Check("input: releasing W cancels the action", inCanceled == 1 && !inAsset.FindAction("Move").IsPressed());
            var jump = inAsset.FindAction("Jump");
            UnityEngine.InputSystem.InputActionRebindingExtensions.ApplyBindingOverride(jump, "<Keyboard>/k");
            Check("input: a binding override replaces the effective path", jump.bindings[0].effectivePath == "<Keyboard>/k" && UnityEngine.InputSystem.InputActionRebindingExtensions.SaveBindingOverridesAsJson(jump).Contains("<Keyboard>/k"));
            Key(Godot.Key.K, true);
        }
        else if (f == 15)
        {
            var jump = inAsset.FindAction("Jump");
            Check("input: the overridden key presses the action", jump.IsPressed() && jump.ReadValue<float>() > 0.5f);
            Key(Godot.Key.K, false);
            var round = UnityEngine.InputSystem.InputActionAsset.FromJson(inAsset.ToJson());
            Check("input: ToJson and FromJson keep the maps", round.FindAction("Player/Move").bindings.Count == 5);
            Spawn(this, "InputHolder", "PlayerInput");
        }
        else if (f == 19)
        {
            Check("input: a PlayerInput component of the scene is attached as a compat class", UnityEngine.InputSystem.PlayerInput.allPlayers.Count == 1);
        }
        else if (f == 22)
        {
            // Cinemachine: the live virtual camera moves the orthographic scene camera to its follow target, inside the confiner.
            var old2d = GetViewport().GetCamera2D(); if (old2d != null) old2d.Enabled = false; // An orthographic Camera3D scene has no Camera2D.
            cineCam = new Camera3D { Name = "CineCamera", Projection = Camera3D.ProjectionType.Orthogonal, Size = 10f, Current = true };
            AddChild(cineCam);
            cineCam.GlobalPosition = new Vector3(0, 0, 10);
            cineTarget = new UnityEngine.GameObject("CineTarget");
            cineTarget.transform.position = new UnityEngine.Vector3(2, 1, 0);
            var vgo = new UnityEngine.GameObject("CineVcam");
            var vc = vgo.AddComponent<global::Cinemachine.CinemachineVirtualCamera>();
            vc.Follow = cineTarget.transform;
            vc.Priority = 20;
            var bounds = new UnityEngine.GameObject("CineBounds");
            var cs = new Godot.CollisionShape2D { Shape = new Godot.RectangleShape2D { Size = new Godot.Vector2(10000, 6000) } };
            bounds.node.AddChild(cs); // 100 x 60 units, centred on the object
            bounds.transform.position = new UnityEngine.Vector3(0, 0, 0);
            var conf = vgo.AddComponent<global::Cinemachine.CinemachineConfiner2D>();
            conf.BoundingShape2D = bounds.AddComponent<UnityEngine.BoxCollider2D>();
        }
        else if (f == 26)
        {
            // Start offset (0,0) - (2,1) = (-2,-1): the camera is at the target plus the offset it began with.
            Check("cinemachine: the scene camera sits at the follow target plus its start offset", Mathf.IsEqualApprox(cineCam.GlobalPosition.X, 0f, 0.01f) && Mathf.IsEqualApprox(cineCam.GlobalPosition.Y, 0f, 0.01f));
            cineTarget.transform.position = new UnityEngine.Vector3(5, 3, 0);
        }
        else if (f == 30)
        {
            Check("cinemachine: the camera follows the moved target", Mathf.IsEqualApprox(cineCam.GlobalPosition.X, 3f, 0.01f) && Mathf.IsEqualApprox(cineCam.GlobalPosition.Y, 2f, 0.01f));
            cineTarget.transform.position = new UnityEngine.Vector3(100, 0, 0);
        }
        else if (f == 34)
        {
            // The view is 10 units high and as wide as the window shows (half width = 5 * aspect): the centre stays that far from x = 50.
            Check("cinemachine: the confiner keeps the view inside the bounds", cineCam.GlobalPosition.X > 20f && cineCam.GlobalPosition.X < 50f);
        }
        else if (f >= 36 && f <= 76) CompositeConfiner(f);
    }
    Camera3D cineCam; UnityEngine.GameObject cineTarget;

    // An object that detaches itself from its scene and persists (SetParent(null) + DontDestroyOnLoad) is found after the scene
    // it came from was unloaded and other scenes became active.
    void PersistentObject(int f)
    {
        if (f == 42)
        {
            var holder = new Node3D { Name = "DM" };
            holder.SetMeta("unity_components", new Godot.Collections.Array {
                new Godot.Collections.Dictionary { { "script", "res://Detacher.cs" }, { "id", 1 }, { "fields", new Godot.Collections.Dictionary() } } });
            var packed = new PackedScene(); packed.Pack(holder); holder.Free();
            ResourceSaver.Save(packed, "user://holder.tscn");
            ProjectSettings.SetSetting("unity_import/build_scenes", new string[] { "user://globalscene.tscn", "user://holder.tscn" });
            UnityEngine.SceneManagement.SceneManager.LoadScene("holder", UnityEngine.SceneManagement.LoadSceneMode.Additive);
        }
        else if (f == 46)
        {
            UnityEngine.SceneManagement.SceneManager.SetActiveScene(UnityEngine.SceneManagement.SceneManager.GetSceneByName("holder"));
            UnityEngine.SceneManagement.SceneManager.LoadScene("globalscene", UnityEngine.SceneManagement.LoadSceneMode.Additive);
            UnityEngine.SceneManagement.SceneManager.SetActiveScene(UnityEngine.SceneManagement.SceneManager.GetSceneByName("globalscene"));
        }
        else if (f == 50) UnityEngine.SceneManagement.SceneManager.UnloadSceneAsync("holder");
        else if (f == 52)
        {
            // A scene whose one object persists itself: only that object survives the unload, not the rest of the scene.
            Node3D Go(string name, string script, Node parent, Node owner)
            {
                var n = new Node3D { Name = name };
                n.SetMeta("unity_components", new Godot.Collections.Array {
                    new Godot.Collections.Dictionary { { "script", "res://" + script + ".cs" }, { "id", 1 }, { "fields", new Godot.Collections.Dictionary() } } });
                if (parent != null) { parent.AddChild(n); n.Owner = owner; }
                return n;
            }
            var host = Go("Host", "Quiet", null, null);
            Go("Other", "Quiet", host, host);
            Go("KeepMe", "Persister", host, host);
            var packed = new PackedScene(); packed.Pack(host); host.Free();
            ResourceSaver.Save(packed, "user://host.tscn");
            ProjectSettings.SetSetting("unity_import/build_scenes", new string[] { "user://globalscene.tscn", "user://holder.tscn", "user://host.tscn" });
            UnityEngine.SceneManagement.SceneManager.LoadScene("host", UnityEngine.SceneManagement.LoadSceneMode.Additive);
        }
        else if (f == 55) UnityEngine.SceneManagement.SceneManager.UnloadSceneAsync("host");
        else if (f == 62)
        {
            // Shaped like a scene full of persistent managers: while the scene lives they stay where they are (no second Awake, found
            // by type and name from the other scenes); when it goes away they move below the tree root with their names kept.
            var bulk = new Node3D { Name = "Bulk" };
            bulk.SetMeta("unity_components", new Godot.Collections.Array {
                new Godot.Collections.Dictionary { { "script", "res://Quiet.cs" }, { "id", 1 }, { "fields", new Godot.Collections.Dictionary() } } });
            foreach (var n in new[] { "Mgr A", "Twin", "Twin", "Mgr B" })
            {
                var c = new Node3D { Name = n };
                c.SetMeta("unity_components", new Godot.Collections.Array {
                    new Godot.Collections.Dictionary { { "script", "res://Counter.cs" }, { "id", 1 }, { "fields", new Godot.Collections.Dictionary() } } });
                bulk.AddChild(c, true); c.Owner = bulk;
            }
            var packed = new PackedScene(); packed.Pack(bulk); bulk.Free();
            ResourceSaver.Save(packed, "user://bulk.tscn");
            ProjectSettings.SetSetting("unity_import/build_scenes", new string[] { "user://globalscene.tscn", "user://holder.tscn", "user://host.tscn", "user://bulk.tscn" });
            UnityEngine.SceneManagement.SceneManager.LoadScene("bulk", UnityEngine.SceneManagement.LoadSceneMode.Additive);
        }
        else if (f == 65)
        {
            var all = UnityEngine.Object.FindObjectsOfType<Counter>();
            var mgr = UnityEngine.GameObject.Find("Mgr B");
            Check("persist: objects stay in their scene, Awake ran once each, found by type and name",
                all.Length == 4 && Counter.awakes == 4 && mgr != null && GetTree().Root.GetNodeOrNull("Mgr B") == null);
            UnityEngine.SceneManagement.SceneManager.UnloadSceneAsync("bulk");
        }
        else if (f == 72)
        {
            // Layers at run time: names from the project settings, a layer change moves the body's collision layer and mask, and
            // Physics.IgnoreLayerCollision changes the masks of existing bodies.
            ProjectSettings.SetSetting("layer_names/3d_physics/layer_9", "Enemies");
            var body = new RigidBody3D { Name = "LayerBody", CollisionLayer = 1, CollisionMask = 0xFFFFFFFF };
            body.SetMeta("unity_components", new Godot.Collections.Array {
                new Godot.Collections.Dictionary { { "script", "res://Quiet.cs" }, { "id", 1 }, { "fields", new Godot.Collections.Dictionary() } } });
            var layerMesh = new MeshInstance3D { Name = "LayerMesh" };
            AddChild(layerMesh);
            var layerLabel = new Node2D { Name = "LayerHolder" };
            var layerSprite = new Sprite2D { Name = "LayerSprite" };
            layerLabel.AddChild(layerSprite);
            body.AddChild(layerLabel);
            AddChild(body);
            var go = UnityEngine.GameObject.FromNode(body);
            go.layer = 5;
            UnityEngine.GameObject.FromNode(layerMesh).layer = 5;
            Check("layers: a layer change sets the render layers of the object's visuals, 2D parents carry the layers below",
                layerMesh.Layers == (1u << 5) && layerSprite.VisibilityLayer == (1u << 5) && layerLabel.VisibilityLayer == (1u << 5));
            bool moved = body.CollisionLayer == (1u << 5) && body.CollisionMask == 0xFFFFFFFF;
            UnityEngine.Physics.IgnoreLayerCollision(5, 6, true);
            bool ignored = UnityEngine.Physics.GetIgnoreLayerCollision(5, 6) && UnityEngine.Physics.GetIgnoreLayerCollision(6, 5) && (body.CollisionMask & (1u << 6)) == 0 && (body.CollisionMask & (1u << 7)) != 0;
            UnityEngine.Physics.IgnoreLayerCollision(5, 6, false);
            bool restored = !UnityEngine.Physics.GetIgnoreLayerCollision(5, 6) && (body.CollisionMask & (1u << 6)) != 0;
            Check("layers: NameToLayer reads project layer names, GetMask builds the mask",
                UnityEngine.LayerMask.NameToLayer("Enemies") == 8 && UnityEngine.LayerMask.GetMask("Enemies", "Default") == ((1 << 8) | 1));
            Check("layers: a layer change moves the collision layer and keeps the mask from the matrix", moved);
            Check("layers: Physics.IgnoreLayerCollision updates existing bodies and can be undone", ignored && restored);
            body.QueueFree();
            layerMesh.QueueFree();
            // A camera that is not the scene's view (overlay or render texture camera) is only a node with recorded settings:
            // scripts still find the component and read them.
            var camNode = new Node3D { Name = "Lacto Camera Test" };
            camNode.SetMeta("unity_components", new Godot.Collections.Array {
                new Godot.Collections.Dictionary { { "script", "res://Quiet.cs" }, { "id", 1 }, { "fields", new Godot.Collections.Dictionary() } } });
            camNode.SetMeta("unity_camera", new Godot.Collections.Dictionary { { "clear_flags", 4 }, { "orthographic", true }, { "ortho_size", 4.0 }, { "culling_mask", 32 }, { "overlay", true } });
            AddChild(camNode);
            var detached = UnityEngine.GameObject.Find("Lacto Camera Test")?.GetComponent<UnityEngine.Camera>();
            Check("camera: an overlay camera node still has a Camera component with its recorded settings",
                detached != null && detached.orthographic && Math.Abs(detached.orthographicSize - 4f) < 0.001f && detached.cullingMask == 32 && (int)detached.clearFlags == 4);
            camNode.QueueFree();
        }
        else if (f == 73)
        {
            // GetComponentInChildren(includeInactive: true) in the parent's Awake finds a component on an inactive descendant.
            Node3D Obj(string name, string script, bool active)
            {
                var n = new Node3D { Name = name, Visible = active };
                n.SetMeta("unity_components", new Godot.Collections.Array {
                    new Godot.Collections.Dictionary { { "script", "res://" + script + ".cs" }, { "id", 1 }, { "fields", new Godot.Collections.Dictionary() } } });
                if (!active) n.SetMeta("unity_self_active", false);
                return n;
            }
            var seeker = Obj("Seeker", "DeepSeeker", true);
            var mid = Obj("Mid", "Quiet", true);
            var deep = Obj("Deep", "DeepChild", false);
            seeker.AddChild(mid); mid.AddChild(deep);
            AddChild(seeker);
        }
        else if (f == 74)
        {
            UnityEngine.PlayerPrefs.SetInt("lifecycle_pref", 7);
            UnityEngine.Time.timeScale = 0.5f;
            UnityEngine.Time.fixedDeltaTime = 0.01f;
        }
        else if (f == 76)
        {
            var prefs = new ConfigFile();
            prefs.Load("user://unity_playerprefs.cfg");
            Check("time: timeScale and fixedDeltaTime reach the engine (time scale, physics ticks)", Math.Abs(Engine.TimeScale - 0.5) < 1e-6 && Engine.PhysicsTicksPerSecond == 100
                && UnityEngine.Time.unscaledDeltaTime >= UnityEngine.Time.deltaTime * 1.9f);
            Check("prefs: PlayerPrefs are written on their own, without Save()", prefs.HasSectionKey("prefs", "lifecycle_pref"));
            UnityEngine.Time.timeScale = 1f;
            UnityEngine.Time.fixedDeltaTime = 1f / 60f;
        }
        else if (f == 75)
        {
            Check("find: GetComponentInChildren(true) in Awake finds a component on an inactive object below", DeepSeeker.foundInAwake == 1);
            GetNodeOrNull("Seeker")?.QueueFree();
        }
        else if (f == 70)
        {
            var all = UnityEngine.Object.FindObjectsOfType<Counter>();
            Check("persist: after the unload all four live below the tree root, Awake did not run again, names kept",
                all.Length == 4 && Counter.awakes == 4 && GetTree().Root.GetNodeOrNull("Mgr A") != null && GetTree().Root.GetNodeOrNull("Mgr B") != null
                && GetTree().Root.GetNodeOrNull("Twin") != null && GetTree().Root.GetNodeOrNull("Twin2") != null && UnityEngine.GameObject.Find("Twin") != null);
        }
        else if (f == 60)
        {
            bool found = UnityEngine.Object.FindFirstObjectByType<Detacher>() != null;
            var dm = UnityEngine.GameObject.Find("DM");
            GD.Print("persist: found=" + found + " go=" + (dm != null) + " parent=" + (dm?.transform.parent == null ? "root-level" : "child"));
            // The non-generic overloads and the class that exists in two Cinemachine namespaces.
            Check("type overloads: GetComponentInChildren/InParent(Type) find the script on the object and below it",
                dm != null && dm.GetComponentInChildren(typeof(Detacher)) != null && dm.GetComponentInParent(typeof(Detacher)) != null && dm.GetComponentsInChildren(typeof(Detacher)).Length == 1);
            Check("persist: only the object that called DontDestroyOnLoad survives the unload of its scene",
                UnityEngine.GameObject.Find("KeepMe") != null && UnityEngine.GameObject.Find("Other") == null && UnityEngine.GameObject.Find("Host") == null);
            Check("find: an object that detached itself and persists is found after its scene was unloaded", found && dm != null);
        }
    }

    // The shape is assigned at run time and is a composite of two boxes: the bounds are the union of both.
    void CompositeConfiner(int f)
    {
        if (f >= 42) { PersistentObject(f); return; }
        if (f == 36)
        {
            var comp = new UnityEngine.GameObject("CompBounds");
            comp.node.AddChild(new Godot.CollisionShape2D { Shape = new Godot.RectangleShape2D { Size = new Godot.Vector2(2500, 6000) }, Position = new Godot.Vector2(-750, 0) });
            comp.node.AddChild(new Godot.CollisionShape2D { Shape = new Godot.RectangleShape2D { Size = new Godot.Vector2(3000, 6000) }, Position = new Godot.Vector2(1500, 0) });
            var c = comp.AddComponent<UnityEngine.CompositeCollider2D>();
            foreach (var b in UnityEngine.UnityRuntime.AllBehaviours())
                if (b is global::Cinemachine.CinemachineConfiner2D conf) { conf.BoundingShape2D = c; conf.InvalidateCache(); }
        }
        else if (f == 37)
        {
            // A scene root that stays below the tree root (it holds objects that survive a scene load) is still searched.
            var stranded = new Node2D { Name = "StrandedScene" };
            GetTree().Root.AddChild(stranded);
            Spawn(stranded, "StrandedObject", "Normal");
        }
        else if (f == 40)
        {
            Check("find: objects below a scene root that stays under the tree root are found by name and by type", UnityEngine.GameObject.Find("StrandedObject") != null && UnityEngine.Object.FindObjectsOfType<Normal>().Length >= 1 && UnityEngine.GameObject.Find("StrandedObject").GetComponent<Normal>() != null);
            Check("cinemachine: a composite shape assigned at run time confines to the union of its boxes", cineCam.GlobalPosition.X > 20f && cineCam.GlobalPosition.X < 26f);
        }
    }

    void ExtraPhase()
    {
        InputStep(frame - extraStart);
        if (frame - extraStart < 76) return;
        Check("additive: the global object's Awake ran before the menu looked for it", Log.addGotInstance);
        Check("additive: FindObjectOfType and GameObject.Find see the additive scene", Log.addFoundObject && Log.addFoundGo);
        Check("additive: two scenes are loaded", Log.addSceneCount == 2);
        Check("additive: an object that survives scene loads is still found", Log.addPersistFound);
        Check("additive: FindGameObjectWithTag and FindGameObjectsWithTag find the tagged object", Log.addFoundTag);
        Check("additive: the unloaded scene is gone", Log.addGoneAfterUnload && Log.addSceneCountAfter == 1);
        Check("additive: SetActiveScene right after the load call works, and back", Log.addActiveSet && Log.addActiveName == "globalscene" && Log.addActiveBack);
        Check("scenes: SetActiveScene raises activeSceneChanged with the old and the new scene", Log.activeEvents.StartsWith("main>globalscene;globalscene>main;") || Log.activeEvents.Contains(">globalscene;globalscene>"));
        Check("scenes: UnloadSceneAsync is done only after the objects are gone, LoadSceneAsync after the load", Log.unloadPending && Log.unloadDone && Log.asyncLoadPending && Log.asyncLoadDone);
        Check("scenes: a scene of the build is invalid until it is loaded, valid while loaded, invalid after unload", Log.notLoadedInvalid && Log.loadedValid && Log.unloadedInvalid);
        Check("objects: Instantiate copies a ScriptableObject with its lists", Log.cloneOk);
        Check("objects: a destroyed object equals null (Unity's ==)", Log.destroyedIsNull);
        Check("invoke: CancelInvoke(name) and IsInvoking", Log.invokeOk);
        Check("components: typed GameObject constructor and AddComponent(Type)", Log.componentOk);
        Check("queries: 2D/3D rays and overlaps ran", Log.queriesRan);
        Check("sliced sprite: SpriteRenderer reads and sets the texture and size", Log.patchOk);
        Check("coroutines: the first wait of a new coroutine ends in a later frame", Log.coFirst == Log.coStart && Log.coSecond > Log.coStart);
        Check("coroutines: CustomYieldInstruction waits until keepWaiting is false", Log.coCustom > Log.coSecond);
        int named = Log.coNamed;
        Check("coroutines: StartCoroutine(name) runs and StopCoroutine(name) stops it", named >= 2 && named <= 12 && Log.coInvoked == 1);
        Check("mouse: enter, over, down, drag, up, up as button and exit reach a 2D collider", Log.mouseLog == "enter,over,down,drag,up,button,exit," || Log.mouseLog.Replace("over,", "").Replace("drag,", "") == "enter,down,up,button,exit," );
        Check("visible: a screen notifier was added for OnBecameVisible / OnBecameInvisible (the dummy renderer never reports it)", clickBody.GetNodeOrNull("UnityVisibility") is VisibleOnScreenNotifier2D);
        Check("mask: the mask sprite is mirrored into the mask view and the masked sprite's shader gets the picture",
            GetTree().Root.GetNodeOrNull("UnitySpriteMaskView/Mirror") != null && (bool)((ShaderMaterial)maskedSprite.Material).GetShaderParameter("mask_ready")
            && Math.Abs((float)((ShaderMaterial)maskedSprite.Material).GetShaderParameter("cutoff") - 0.4f) < 0.001f);
        UnityEngine.Application.Quit();
        Check("quit: OnApplicationQuit, OnDisable, OnDestroy run once, in that order, with the objects alive", Log.quitOrder == "quit,alive,disable,destroy");
        Finish();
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
        if (s > 0 && s - 1 < names.Length) EndScenario(s - 1);
        if (s >= names.Length + 1) { Check("audio-destroyed: the source was read, also after its object was destroyed", Log.audioReads > 0); StartExtra(); return; }
        if (s == names.Length) { if (arena != null && IsInstanceValid(arena)) { RemoveChild(arena); arena.Free(); } return; }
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
            case "light2d": { var l = Spawn(arena, "Lamp", "LightFlicker"); l.AddChild(new PointLight2D { Name = "Light" }); break; }
            case "anim-events":
            {
                // The importer's relay node (a plain node with the same signal here) fires the events of a clip.
                var n = Spawn(arena, "Eventful", "EventUser");
                var relay = new Node { Name = "UnityAnimationEvents" };
                relay.AddUserSignal("event_fired", new Godot.Collections.Array { new Godot.Collections.Dictionary { { "name", "method" }, { "type", (int)Variant.Type.String } }, new Godot.Collections.Dictionary { { "name", "i" }, { "type", (int)Variant.Type.Int } }, new Godot.Collections.Dictionary { { "name", "f" }, { "type", (int)Variant.Type.Float } }, new Godot.Collections.Dictionary { { "name", "s" }, { "type", (int)Variant.Type.String } } });
                n.AddChild(relay);
                break;
            }
            case "animated-fields":
            {
                var n = Spawn(arena, "Animated", "AnimatedFieldUser");
                n.SetMeta("unity_animated_fields", new string[] { "currentDirection", "currentFrame", "tint.g", "tint.a" });
                n.SetMeta("unity_field_tint_g", 0.25);
                n.SetMeta("unity_field_tint_a", 0.5);
                n.SetMeta("unity_field_currentDirection", 2.0);
                n.SetMeta("unity_field_currentFrame", 3.4);
                break;
            }
            case "canvas-space":
            {
                // A Screen Space - Camera canvas of scale 0 with its own orthographic camera below it (Unity size 5 = Godot size 10, 200 units behind the
                // canvas) and content 1500 units in front, scaler reference 1980x720, match 0.5.
                var layer = new CanvasLayer { Name = "PortraitCanvas" };
                layer.SetMeta("unity_go", true);
                layer.SetMeta("unity_canvas_scaler", new Godot.Collections.Dictionary { { "mode", 1 }, { "reference_resolution", new Vector2(1980, 720) }, { "match", 0.5 }, { "scale_factor", 1.0 }, { "screen_match_mode", 0 } });
                arena.AddChild(layer);
                var holder = new Node3D { Name = "CanvasSpace", Scale = new Vector3(1e-6f, 1e-6f, 1e-6f) };
                holder.SetMeta("unity_canvas_space", new Godot.Collections.Dictionary { { "mode", 1 }, { "plane_distance", 100.0 }, { "camera", 0L }, { "rotation", Quaternion.Identity } });
                layer.AddChild(holder);
                holder.AddChild(new Camera3D { Name = "PortraitCamera", Projection = Camera3D.ProjectionType.Orthogonal, Size = 10, Near = 1, Far = 30, Position = new Vector3(0, 0, 200) });
                holder.AddChild(new Node3D { Name = "Portrait", Position = new Vector3(0, 0, -1500) });
                break;
            }
            case "audio-destroyed": { var a = Spawn(arena, "Sound", "AudioUser"); a.AddChild(new AudioStreamPlayer3D { Name = "Player" }); break; }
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
            case "light2d": { var pl = arena.GetNode("Lamp/Light") as PointLight2D; Check("light2d: GetComponent<Light2D> finds the 2D light and drives it", Log.last == "light ok" && pl != null && Mathf.IsEqualApprox(pl.Energy, 0.5f)); break; }
            case "anim-events":
                // The scripts are bound by now: the relay's signal reaches them.
                var relayNode = arena.GetNode("Eventful/UnityAnimationEvents");
                relayNode.EmitSignal("event_fired", "PlayFootstep", 0, 0.0, "");
                relayNode.EmitSignal("event_fired", "CallEventOneShot", 7, 0.0, "");
                relayNode.EmitSignal("event_fired", "NoSuchMethod", 0, 0.0, "");
                Check("anim-events: the event reaches the script's method without and with a parameter (int 7), a missing method does no harm", Log.last == "events 1 1 7"); break;
            case "animated-fields": Check("animated-fields: clip values reach the script's fields (private float, rounded int, a part of a Color) before LateUpdate and OnDidApplyAnimationProperties ran", Log.last == "animated 2 3 0.3 0.5 applied"); break; // 0.25 prints as 0.3 (round to even is not used by "0.#")
            case "canvas-space":
            {
                var win = GetWindow();
                float h = win.Size.Y / win.ContentScaleFactor, w = win.Size.X / win.ContentScaleFactor;
                float f = (float)Math.Pow(2.0, Mathf.Lerp(Math.Log(w / 1980.0, 2.0), Math.Log(h / 720.0, 2.0), 0.5));
                float expected = f * 2f * 5f / h;
                var hold = arena.GetNode<Node3D>("PortraitCanvas/CanvasSpace");
                var cam = hold.GetNode<Camera3D>("PortraitCamera");
                var por = hold.GetNode<Node3D>("Portrait");
                float distance = (cam.GlobalPosition - por.GlobalPosition).Length();
                bool inView = !cam.IsPositionBehind(por.GlobalPosition) && distance > cam.Near && distance < cam.Far;
                Check($"canvas-space: the canvas scale comes from camera size, screen height and scaler factor ({hold.Scale.X:0.#####} vs {expected:0.#####}) and the portrait is {distance:0.#} in front of the camera, inside near/far", Mathf.Abs(hold.Scale.X - expected) < expected * 0.01f && inView && Mathf.Abs(cam.Size - 10f) < 1e-4f);
                break;
            }
            case "stub-like": Check("stub-like: a null reference is caught and Start still ran", Log.last == "null reference caught" && Log.afterSurvivor == 1); break;
        }
    }
}
