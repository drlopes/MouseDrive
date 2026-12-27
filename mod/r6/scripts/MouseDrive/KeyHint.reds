// MouseDrive 0.8 - the row in the game's own list of keys while driving.
// The game draws the row. It only knows the pictures of its own actions, so the row is made with
// one of those (left click) and then given the picture of the key chosen in Mod Settings.

public class MouseDriveHint extends IScriptable {
  private let shown: Bool;
  private let label: String;
  private let key: EInputKey;
  private let display: wref<inkInputDisplayController>;
  private let picture: CName;
  private let next: Float;
  private let tries: Int32;
  private let sent: Int32;

  // Called all the time while in a vehicle; does something only when needed.
  public final func Update(player: ref<PlayerPuppet>, show: Bool, label: String, key: EInputKey) -> Void {
    if !show && !this.shown {
      return;
    }
    let game: GameInstance = player.GetGame();
    let now: Float = EngineTime.ToFloat(GameInstance.GetEngineTime(game));
    if NotEquals(show, this.shown) || (show && (NotEquals(label, this.label) || NotEquals(key, this.key))) {
      this.Remove(game);
      this.shown = show;
      this.label = label;
      this.key = key;
      this.sent = 0;
      if show {
        this.Send(game, now);
      }
      return;
    }
    if now < this.next {
      return;
    }
    this.next = now + 0.5;
    if IsDefined(this.display) && Equals(this.Picture(this.display), this.picture) {
      return;
    }
    // New, or the game redrew it with its own picture.
    this.display = this.Find();
    if IsDefined(this.display) {
      this.SetPicture();
      this.tries = 0;
      this.sent = 0;
      return;
    }
    // Not there (yet). Rather no row than one with the wrong key; the left mouse button is right as it is.
    this.next = now + 0.1;
    this.tries += 1;
    if this.tries > 20 && Equals(this.key, EInputKey.IK_LeftMouse) {
      this.next = now + 5.0;
      return;
    }
    if this.tries > 20 {
      FTLogWarning("[MouseDrive] the key hint was not found in the HUD");
      this.Remove(game);
      if this.sent < 3 {
        this.Send(game, now);
      } else {
        this.next = now + 30.0;
      }
    }
  }

  private final func Send(game: GameInstance, now: Float) -> Void {
    let data: InputHintData;
    data.action = n"click_devices";
    data.source = n"MouseDrive";
    data.localizedLabel = this.label;
    data.holdIndicationType = inkInputHintHoldIndicationType.Hold;
    data.sortingPriority = 3; // Draw Weapon 1, Switch Camera 2, Get off 127
    SendInputHintData(game, true, data);
    this.display = null;
    this.tries = 0;
    this.sent += 1;
    this.next = now + 0.02;
  }

  private final func Remove(game: GameInstance) -> Void {
    let event: ref<DeleteInputHintBySourceEvent> = new DeleteInputHintBySourceEvent();
    event.source = n"MouseDrive";
    event.targetHintContainer = n"GameplayInputHelper";
    GameInstance.GetUISystem(game).QueueEvent(event);
    this.display = null;
    this.tries = 0;
  }

  private final func SetPicture() -> Void {
    let data: inkInputKeyData = new inkInputKeyData();
    inkInputKeyData.SetInputKey(data, this.key);
    inkInputKeyData.SetIsHoldInput(data, true);
    this.display.SetInputKey(data);
    this.picture = this.Picture(this.display);
  }

  private final func Picture(display: wref<inkInputDisplayController>) -> CName {
    let icon: wref<inkImage> = inkWidgetRef.Get(display.iconRef) as inkImage;
    return IsDefined(icon) ? icon.GetTexturePart() : n"None";
  }

  // The list is somewhere in the HUD. Ours is the row that has our label.
  @if(ModuleExists("Codeware"))
  private final func Find() -> wref<inkInputDisplayController> {
    let layer: ref<inkLayerWrapper> = GameInstance.GetInkSystem().GetLayer(n"inkHUDLayer");
    if !IsDefined(layer) {
      return null;
    }
    let controllers: array<wref<inkIGameController>> = layer.GetGameControllers();
    let i: Int32 = 0;
    while i < ArraySize(controllers) {
      let list: wref<InputHintManagerGameController> = controllers[i] as InputHintManagerGameController;
      if IsDefined(list) {
        let row: wref<InputHintController> = this.FindRow(list.GetRootWidget(), 0);
        if IsDefined(row) {
          return this.FindDisplay(inkWidgetRef.Get(row.inputDisplayContainer), 0);
        }
      }
      i += 1;
    }
    return null;
  }

  @if(!ModuleExists("Codeware"))
  private final func Find() -> wref<inkInputDisplayController> {
    return null;
  }

  private final func FindRow(widget: wref<inkWidget>, depth: Int32) -> wref<InputHintController> {
    if !IsDefined(widget) || depth > 8 {
      return null;
    }
    let row: wref<InputHintController> = widget.GetController() as InputHintController;
    if IsDefined(row) {
      return Equals(StrLower(inkTextRef.GetText(row.textWidgetRef)), StrLower(this.label)) ? row : null;
    }
    let parent: wref<inkCompoundWidget> = widget as inkCompoundWidget;
    let i: Int32 = 0;
    while IsDefined(parent) && i < parent.GetNumChildren() {
      row = this.FindRow(parent.GetWidgetByIndex(i), depth + 1);
      if IsDefined(row) {
        return row;
      }
      i += 1;
    }
    return null;
  }

  private final func FindDisplay(widget: wref<inkWidget>, depth: Int32) -> wref<inkInputDisplayController> {
    if !IsDefined(widget) || depth > 4 {
      return null;
    }
    let display: wref<inkInputDisplayController> = widget.GetController() as inkInputDisplayController;
    if IsDefined(display) {
      return display;
    }
    let parent: wref<inkCompoundWidget> = widget as inkCompoundWidget;
    let i: Int32 = 0;
    while IsDefined(parent) && i < parent.GetNumChildren() {
      display = this.FindDisplay(parent.GetWidgetByIndex(i), depth + 1);
      if IsDefined(display) {
        return display;
      }
      i += 1;
    }
    return null;
  }
}
