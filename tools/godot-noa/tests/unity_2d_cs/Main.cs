using Godot;
using System.Collections.Generic;

// A Unity script as users write it: runs through UnityBehaviourHost on a 2D game object.
public class Mover : UnityEngine.MonoBehaviour
{
    public static int Updates;
    public static UnityEngine.Vector3 StartPosition;
    void Start()
    {
        StartPosition = transform.position;
        UnityEngine.Debug.Log("Mover.Start on " + gameObject.name + " at " + transform.position);
        GetComponent<UnityEngine.Rigidbody2D>().velocity = new UnityEngine.Vector2(1f, 2f);
        GetComponent<UnityEngine.Animator>().SetTrigger("jump");
    }
    void Update() { Updates++; }
}

public partial class Main : Node
{
    int frames;
    int failures;
    Node2D player, hand;
    void Check(bool ok, string what) { GD.Print(ok ? "ok   " : "FAIL ", what); if (!ok) failures++; }
    static bool Near(float a, float b) => System.Math.Abs(a - b) < 0.01f;

    public override void _Ready()
    {
        var body = new RigidBody2D { Name = "Player", GlobalPosition = new Vector2(200, -300), GravityScale = 0f }; // No gravity: positions stay put.
        player = body;
        player.SetMeta("unity_go", true);
        player.SetMeta("unity_tag", "Player");
        AddChild(player);
        player.AddChild(new Sprite2D { Name = "Sprite" });
        player.AddChild(new CollisionShape2D { Name = "Shape" });
        hand = new Node2D { Name = "Hand", Position = new Vector2(50, 0) };
        hand.SetMeta("unity_go", true);
        player.AddChild(hand);
        // Animator parts, as the import builds them.
        var ap = new AnimationPlayer { Name = "AnimationPlayer" };
        player.AddChild(ap);
        var lib = new AnimationLibrary();
        foreach (var n in new[] { "Idle", "Jump" }) lib.AddAnimation(n, new Animation { Length = 1f });
        ap.AddAnimationLibrary("", lib);
        var vars = new AnimatorVariables { Name = "AnimatorVariables" };
        player.AddChild(vars);
        vars.SetValue("jump", false);
        var sm = new AnimationNodeStateMachine();
        sm.AddNode("Idle", new AnimationNodeAnimation { Animation = "Idle" });
        sm.AddNode("Jump", new AnimationNodeAnimation { Animation = "Jump" });
        sm.AddTransition("Start", "Idle", new AnimationNodeStateMachineTransition { AdvanceMode = AnimationNodeStateMachineTransition.AdvanceModeEnum.Auto });
        sm.AddTransition("Idle", "Jump", new AnimationNodeStateMachineTransition { AdvanceMode = AnimationNodeStateMachineTransition.AdvanceModeEnum.Auto, SwitchMode = AnimationNodeStateMachineTransition.SwitchModeEnum.Immediate, AdvanceExpression = "jump" });
        vars.AddTransitionInfo("Start", "Idle", new string[0]);
        vars.AddTransitionInfo("Idle", "Jump", new[] { "jump" });
        var tree = new AnimationTree { Name = "AnimationTree" };
        player.AddChild(tree);
        tree.AnimPlayer = "../AnimationPlayer";
        tree.TreeRoot = sm;
        tree.AdvanceExpressionBaseNode = "../AnimatorVariables";
        tree.Active = true;
        // The script host (the importer's UnityBehaviourHost node).
        player.AddChild(new UnityEngine.UnityBehaviourHost { Name = "Mover", ScriptName = "Mover" });
    }

    public override void _Process(double delta)
    {
        frames++;
        if (frames < 5) return;
        var go = UnityEngine.GameObject.FromNode(player);
        var rb = go.GetComponent<UnityEngine.Rigidbody2D>();
        Check(go != null && go.name == "Player", "GameObject wraps the Node2D");
        Check(Mover.Updates > 0, "script Update runs on a 2D object");
        Check(rb != null, "Rigidbody2D found");
        Check(Near(rb.velocity.x, 1f) && Near(rb.velocity.y, 2f), "velocity in Unity units, y up");
        var gv = PhysicsServer2D.BodyGetState(((RigidBody2D)player).GetRid(), PhysicsServer2D.BodyState.LinearVelocity).AsVector2();
        Check(System.Math.Abs(gv.X - 100f) < 15f && System.Math.Abs(gv.Y + 200f) < 15f, "Godot velocity is 100 px/unit, y down");
        Check(Near(Mover.StartPosition.x, 2f) && Near(Mover.StartPosition.y, 3f), "position (200,-300 px) = Unity (2,3)");
        go.transform.position = new UnityEngine.Vector3(1f, -1f, 0f);
        Check(Near(player.GlobalPosition.X, 100f) && Near(player.GlobalPosition.Y, 100f), "setting position converts back");
        go.transform.eulerAngles = new UnityEngine.Vector3(0f, 0f, 90f);
        Check(Near(player.GlobalRotation, -Mathf.Pi / 2f), "z rotation 90 deg counter-clockwise = -pi/2 in Godot");
        Check(Near(go.transform.eulerAngles.z, 90f), "rotation reads back as 90");
        rb.angularVelocity = 90f;
        Check(Near(((RigidBody2D)player).AngularVelocity, -Mathf.Pi / 2f), "angular velocity sign");
        Check(go.transform.childCount == 1, "children: only the Hand, not Sprite/Shape/Animator nodes");
        var hgo = go.transform.GetChild(0).gameObject;
        Check(hgo.name == "Hand" && hgo.transform.parent.gameObject == go, "child and parent");
        Check(Near(hgo.transform.localPosition.x, 0.5f), "local position 50 px = 0.5 units");
        // Rotated 90 deg: the hand at local (0.5,0) is now at world offset (0, 0.5) from the player at (1,-1).
        Check(Near(hgo.transform.position.x, 1f) && Near(hgo.transform.position.y, -0.5f), "world position of a child follows the parent rotation");
        Check(UnityEngine.GameObject.Find("Hand") != null, "GameObject.Find");
        Check(UnityEngine.GameObject.FindWithTag("Player") == go, "FindWithTag");
        go.SetActive(false);
        Check(!player.Visible && !go.activeSelf, "SetActive(false)");
        var anim = go.GetComponent<UnityEngine.Animator>();
        Check(anim != null && anim.HasParameter("jump"), "Animator on a 2D object");
        Check(anim.IsInState("Jump") && !anim.GetBool("jump"), "trigger set by the script was consumed by the transition");
        GD.Print(failures == 0 ? "ALL OK" : "FAILURES: " + failures);
        GetTree().Quit(failures == 0 ? 0 : 1);
    }
}
