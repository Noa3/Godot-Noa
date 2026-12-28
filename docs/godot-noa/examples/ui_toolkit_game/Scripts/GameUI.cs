using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UIElements;

// The data the HUD shows. Plain C# fields and properties; the UXML binds to them by name.
public class Player
{
    public string title = "Ada  Lv 3";
    public float hp = 72;
    public float mana = 40;
    public int coins = 120;
    public string coinsText => coins + " coins";
}

public class Item
{
    public string name;
    public string description;
    public int count;
}

// Pause menu, inventory and HUD, written only with Unity's UI Toolkit names (Q<T>, clicked, RegisterCallback, schedule,
// ListView.makeItem/bindItem, dataSource). A MonoBehaviour in an imported Unity project would look the same.
public class GameUI
{
    public readonly Player player = new Player();
    public readonly List<Item> items = new List<Item>
    {
        new Item { name = "Health Potion", description = "Restores 40 health. Tastes of cherries.", count = 3 },
        new Item { name = "Mana Potion", description = "Restores 30 mana. Slightly glows.", count = 2 },
        new Item { name = "Iron Key", description = "Opens the gate of the old mill.", count = 1 },
        new Item { name = "Torch", description = "Burns for ten minutes in the cave.", count = 5 },
        new Item { name = "Old Map", description = "Shows the valley. The north is torn off.", count = 1 },
        new Item { name = "Lockpick", description = "Breaks easily, opens almost anything.", count = 4 },
        new Item { name = "Gold Ring", description = "Engraved with a name nobody remembers.", count = 1 },
        new Item { name = "Bread", description = "Restores 10 health.", count = 6 },
        new Item { name = "Rope", description = "Fifteen meters, still good.", count = 2 },
        new Item { name = "Arrows", description = "For the bow in slot 2.", count = 20 },
    };

    public bool paused;
    public bool inventoryOpen;
    public int uses;
    public System.Action quit;

    readonly VisualElement hud, pause, inventory;
    readonly VisualElement options;
    readonly ListView list;
    readonly Label itemName, itemDesc, summary;
    readonly Slider volume;
    readonly Toggle fullscreen;
    readonly DropdownField quality;

    public GameUI(VisualElement hudRoot, VisualElement pauseRoot, VisualElement inventoryRoot)
    {
        hud = hudRoot;
        pause = pauseRoot.Q("pause");
        inventory = inventoryRoot.Q("inventory");
        hud.dataSource = player;   // the HUD's bindings read hp, mana, title and coinsText from here

        // Pause menu: buttons call back with clicked, like Button.clicked in Unity.
        pause.Q<Button>("resume").clicked += () => SetPaused(false);
        pause.Q<Button>("open-inventory").clicked += () => OpenInventory(true);
        pause.Q<Button>("open-options").clicked += () => options.ToggleInClassList("hidden");
        pause.Q<Button>("quit").clicked += () => quit?.Invoke();
        options = pause.Q("options");
        volume = pause.Q<Slider>("volume");
        fullscreen = pause.Q<Toggle>("fullscreen");
        quality = pause.Q<DropdownField>("quality");
        summary = pause.Q<Label>("options-summary");
        volume.RegisterValueChangedCallback(e => UpdateSummary());
        fullscreen.RegisterValueChangedCallback(e => UpdateSummary());
        quality.RegisterValueChangedCallback(e => UpdateSummary());
        UpdateSummary();

        // Inventory: a virtualized ListView filled like in Unity.
        list = inventory.Q<ListView>("items");
        itemName = inventory.Q<Label>("item-name");
        itemDesc = inventory.Q<Label>("item-desc");
        list.makeItem = () =>
        {
            var row = new VisualElement();
            row.AddToClassList("row");
            row.Add(new Label { name = "n" });
            var count = new Label { name = "c" };
            count.AddToClassList("row__count");
            row.Add(count);
            return row;
        };
        list.bindItem = (element, i) =>
        {
            element.Q<Label>("n").text = items[i].name;
            element.Q<Label>("c").text = "x" + items[i].count;
        };
        list.itemsSource = items;
        list.selectionChanged += selected =>
        {
            foreach (var o in selected) ShowItem((Item)o);
        };
        list.itemsChosen += chosen => { foreach (var o in chosen) Use((Item)o); };
        inventory.Q<Button>("use").clicked += () => { if (list.selectedItem != null) Use((Item)list.selectedItem); };
        inventory.Q<Button>("close").clicked += () => OpenInventory(false);

        // Something moves while the game runs, so the bound HUD has something to show.
        hud.schedule.Execute(Tick).Every(500);
    }

    void Tick()
    {
        if (paused) return;
        player.coins += 3;
        player.mana = Mathf.Min(100, player.mana + 2);
        player.hp = Mathf.Min(100, player.hp + 1);
    }

    public void SelectSlot(int index)
    {
        for (int i = 0; i < 5; i++)
            hud.Q("slot-" + i).EnableInClassList("slot--selected", i == index);
    }

    void UpdateSummary()
    {
        summary.text = "Volume " + Mathf.RoundToInt(volume.value) + ", " + quality.value + ", " + (fullscreen.value ? "fullscreen" : "windowed");
    }

    void ShowItem(Item item)
    {
        itemName.text = item.name;
        itemDesc.text = item.description + "  (x" + item.count + ")";
    }

    public void Use(Item item)
    {
        if (item.count <= 0) return;
        item.count--;
        uses++;
        if (item.name == "Health Potion") player.hp = Mathf.Min(100, player.hp + 40);
        if (item.name == "Mana Potion") player.mana = Mathf.Min(100, player.mana + 30);
        ShowItem(item);
        list.RefreshItems();
    }

    public void SetPaused(bool value)
    {
        paused = value;
        if (value)
        {
            Show(pause);
        }
        else
        {
            if (inventoryOpen) { inventoryOpen = false; Hide(inventory); }
            Hide(pause);
        }
    }

    public void OpenInventory(bool open)
    {
        inventoryOpen = open;
        if (open)
        {
            Hide(pause);
            Show(inventory);
            list.schedule.Execute(() => list.Focus()).StartingIn(60);
        }
        else
        {
            Hide(inventory);
            Show(pause);
        }
    }

    // The B button, Escape in a sub menu: go back one level.
    public void Cancel()
    {
        if (inventoryOpen) OpenInventory(false);
        else if (paused) SetPaused(false);
    }

    // Overlays fade in with USS transitions: "gone" (display: none) is removed first, "shown" one tick later so the
    // transition has an old value to start from.
    static readonly Dictionary<VisualElement, IVisualElementScheduledItem> pending = new Dictionary<VisualElement, IVisualElementScheduledItem>();

    static void Show(VisualElement overlay)
    {
        if (pending.TryGetValue(overlay, out var old)) old.Pause();
        overlay.RemoveFromClassList("overlay--gone");
        pending[overlay] = overlay.schedule.Execute(() => overlay.AddToClassList("overlay--shown")).StartingIn(30);
    }

    static void Hide(VisualElement overlay)
    {
        if (pending.TryGetValue(overlay, out var old)) old.Pause();
        overlay.RemoveFromClassList("overlay--shown");
        pending[overlay] = overlay.schedule.Execute(() => overlay.AddToClassList("overlay--gone")).StartingIn(260);
    }
}
