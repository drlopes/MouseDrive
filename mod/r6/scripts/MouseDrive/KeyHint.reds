// MouseDrive 0.9 - the row in the game's own list of keys while driving.
// The game draws the row. It only knows the pictures of its own actions, so the row is made with
// one of those (left click) and then given the picture of the key chosen in Mod Settings.

public class MouseDriveHint extends IScriptable {
  private let asked: Bool;                               // the row has been asked for
  private let label: String;
  private let key: EInputKey;
  private let changed: wref<inkInputDisplayController>;  // the last key we changed, and what it showed before
  private let before: CName;
  private let done: array<wref<inkInputDisplayController>>; // rows that have our key
  private let next: Float;
  private let settled: Float;
  private let tries: Int32;
  private let lines: Int32;

  // Called all the time while in a vehicle; does something only when needed.
  public final func Update(player: ref<PlayerPuppet>, show: Bool, label: String, key: EInputKey) -> Void {
    let game: GameInstance = player.GetGame();
    if !show {
      if this.asked {
        this.Remove(game);
      }
      return;
    }
    if this.asked && NotEquals(label, this.label) {
      this.Remove(game);
    }
    let now: Float = EngineTime.ToFloat(GameInstance.GetEngineTime(game));
    if !this.asked {
      // Right after loading a save the list doesn't exist yet, and asking would be for nothing.
      if now >= this.next {
        if this.IsListReady(game) {
          this.label = label;
          this.key = key;
          this.Ask(game);
          this.next = now + 0.02;
          this.settled = now + 1.0;
        } else {
          this.next = now + 0.25;
        }
      }
      return;
    }
    let newKey: Bool = NotEquals(key, this.key);
    if now < this.next && !newKey {
      return;
    }
    if newKey {
      this.key = key;
      this.settled = now + 1.0;
      ArrayClear(this.done);
    }
    // The game may redraw a row at any time, so every row of ours is looked at now and then.
    let rows: array<wref<inkInputDisplayController>> = this.Find();
    let i: Int32 = 0;
    while i < ArraySize(rows) {
      if !this.IsDone(rows[i]) || Equals(rows[i].GetInputAction(), n"mouse_left") {
        this.ShowKey(rows[i]);
      }
      i += 1;
    }
    this.tries = ArraySize(rows) > 0 ? 0 : this.tries + 1;
    this.next = now + (now < this.settled || this.tries > 0 ? 0.05 : 0.5);
    if now >= this.settled {
      this.CheckPicture();
    }
    if this.tries > 60 {
      // Gone, or never arrived.
      this.Note("not in the list, asking again");
      this.Remove(game);
      this.next = now + 5.0;
    }
  }

  private final func Ask(game: GameInstance) -> Void {
    let data: InputHintData;
    data.action = n"mouse_left"; // has exactly one button, so one picture
    data.source = n"MouseDrive";
    data.localizedLabel = this.label;
    data.holdIndicationType = inkInputHintHoldIndicationType.Hold;
    data.sortingPriority = 3; // Draw Weapon 1, Switch Camera 2, Get off 127
    SendInputHintData(game, true, data);
    this.asked = true;
    this.changed = null;
    ArrayClear(this.done);
    this.tries = 0;
  }

  private final func Remove(game: GameInstance) -> Void {
    let event: ref<DeleteInputHintBySourceEvent> = new DeleteInputHintBySourceEvent();
    event.source = n"MouseDrive";
    event.targetHintContainer = n"GameplayInputHelper";
    GameInstance.GetUISystem(game).QueueEvent(event);
    this.asked = false;
    this.changed = null;
    ArrayClear(this.done);
    this.tries = 0;
    this.next = 0.0;
  }

  private final func IsListReady(game: GameInstance) -> Bool {
    let schemes: ref<IBlackboard> = GameInstance.GetBlackboardSystem(game).Get(GetAllBlackboardDefs().InputSchemes);
    if !IsDefined(schemes) {
      return false;
    }
    let value: Variant = schemes.GetVariant(GetAllBlackboardDefs().InputSchemes.InitializedInputHintManagerList);
    if !IsDefined(value) {
      return false;
    }
    let lists: array<CName> = FromVariant<array<CName>>(value);
    return ArrayContains(lists, n"GameplayInputHelper");
  }

  private final func IsDone(row: wref<inkInputDisplayController>) -> Bool {
    let i: Int32 = 0;
    while i < ArraySize(this.done) {
      if this.done[i] == row {
        return true;
      }
      i += 1;
    }
    return false;
  }

  // As long as the row has an action, the game draws the action's own key. So that goes first.
  private final func ShowKey(row: wref<inkInputDisplayController>) -> Void {
    let data: inkInputKeyData = new inkInputKeyData();
    inkInputKeyData.SetInputKey(data, this.key);
    inkInputKeyData.SetIsHoldInput(data, true);
    this.changed = row;
    if !this.IsDone(row) {
      ArrayPush(this.done, row);
    }
    this.before = this.Picture(row);
    row.SetInputAction(n"None");
    row.SetHoldIndicatorType(inkInputHintHoldIndicationType.Hold);
    row.SetInputKey(data);
    this.Note(this.label + ", " + this.KeyName() + ", picture " + NameToString(this.before) + " -> " + NameToString(this.Picture(row)));
  }

  // If the game didn't take the key, put the picture of a keyboard key there ourselves.
  private final func CheckPicture() -> Void {
    if !IsDefined(this.changed) {
      return;
    }
    let icon: wref<inkImage> = inkWidgetRef.Get(this.changed.iconRef) as inkImage;
    let wanted: CName = StringToName("kb_" + StrLower(StrMid(this.KeyName(), 3)));
    if IsDefined(icon) && !StrContains(this.KeyName(), "Mouse") && Equals(icon.GetTexturePart(), this.before) && NotEquals(this.before, wanted) {
      icon.SetAtlasResource(r"base\\gameplay\\gui\\common\\input\\icons_keyboard.inkatlas");
      icon.SetTexturePart(wanted);
      this.Note("picture set by hand, " + NameToString(icon.GetTexturePart()));
    }
    this.changed = null;
  }

  private final func Note(text: String) -> Void {
    this.lines += 1;
    if this.lines <= 30 {
      FTLog("[MouseDrive] key hint: " + text);
    }
  }

  private final func KeyName() -> String {
    return EnumValueToString("EInputKey", Cast<Int64>(EnumInt(this.key)));
  }

  private final func Picture(row: wref<inkInputDisplayController>) -> CName {
    let icon: wref<inkImage> = inkWidgetRef.Get(row.iconRef) as inkImage;
    return IsDefined(icon) ? icon.GetTexturePart() : n"None";
  }

  // The list is somewhere in the HUD. Ours are the rows with our label.
  @if(ModuleExists("Codeware"))
  private final func Find() -> array<wref<inkInputDisplayController>> {
    let found: array<wref<inkInputDisplayController>>;
    let layer: ref<inkLayerWrapper> = GameInstance.GetInkSystem().GetLayer(n"inkHUDLayer");
    if !IsDefined(layer) {
      return found;
    }
    let controllers: array<wref<inkIGameController>> = layer.GetGameControllers();
    let i: Int32 = 0;
    while i < ArraySize(controllers) {
      let list: wref<InputHintManagerGameController> = controllers[i] as InputHintManagerGameController;
      if IsDefined(list) {
        this.FindRows(list.GetRootWidget(), 0, found);
      }
      i += 1;
    }
    return found;
  }

  @if(!ModuleExists("Codeware"))
  private final func Find() -> array<wref<inkInputDisplayController>> {
    let found: array<wref<inkInputDisplayController>>;
    return found;
  }

  private final func FindRows(widget: wref<inkWidget>, depth: Int32, out found: array<wref<inkInputDisplayController>>) -> Void {
    if !IsDefined(widget) || depth > 8 {
      return;
    }
    let row: wref<InputHintController> = widget.GetController() as InputHintController;
    if IsDefined(row) {
      if Equals(StrLower(inkTextRef.GetText(row.textWidgetRef)), StrLower(this.label)) {
        this.FindDisplays(inkWidgetRef.Get(row.inputDisplayContainer), 0, found);
      }
      return;
    }
    let parent: wref<inkCompoundWidget> = widget as inkCompoundWidget;
    let i: Int32 = 0;
    while IsDefined(parent) && i < parent.GetNumChildren() {
      this.FindRows(parent.GetWidgetByIndex(i), depth + 1, found);
      i += 1;
    }
  }

  private final func FindDisplays(widget: wref<inkWidget>, depth: Int32, out found: array<wref<inkInputDisplayController>>) -> Void {
    if !IsDefined(widget) || depth > 4 {
      return;
    }
    let display: wref<inkInputDisplayController> = widget.GetController() as inkInputDisplayController;
    if IsDefined(display) {
      ArrayPush(found, display);
      return;
    }
    let parent: wref<inkCompoundWidget> = widget as inkCompoundWidget;
    let i: Int32 = 0;
    while IsDefined(parent) && i < parent.GetNumChildren() {
      this.FindDisplays(parent.GetWidgetByIndex(i), depth + 1, found);
      i += 1;
    }
  }
}
