// MouseDrive 0.6 - tells the plugin where the camera looks and when it may steer.
// The steering itself is in red4ext/plugins/MouseDrive/MouseDrive.dll.

// flags: 1 = the mouse may steer
// returns: 1 = steering with the mouse right now
public static native func MouseDrive_Feed(vehicle: wref<VehicleObject>, flags: Int32, speed: Float, key: Int32, sensitivity: Float, aim: Float, view: Int32, lookX: Float, lookY: Float, carX: Float, carY: Float) -> Int32;

public class MouseDriveSettings extends IScriptable {
  @runtimeProperty("ModSettings.mod", "MouseDrive")
  @runtimeProperty("ModSettings.category", "Mouse steering")
  @runtimeProperty("ModSettings.displayName", "Hold to steer")
  @runtimeProperty("ModSettings.description", "Hold this while driving and the vehicle goes where you look. It does nothing while a weapon is out.")
  public let mouseDriveKey: EInputKey = EInputKey.IK_LeftMouse;

  @runtimeProperty("ModSettings.mod", "MouseDrive")
  @runtimeProperty("ModSettings.category", "Mouse steering")
  @runtimeProperty("ModSettings.displayName", "First-person sensitivity (%)")
  @runtimeProperty("ModSettings.description", "How hard the vehicle turns when you look to the side in first person. Lower is calmer, higher is sharper. Third person is not affected.")
  @runtimeProperty("ModSettings.min", "10")
  @runtimeProperty("ModSettings.max", "200")
  @runtimeProperty("ModSettings.step", "5")
  public let mouseDriveFirstPerson: Int32 = 75;

  @if(ModuleExists("ModSettingsModule"))
  public func Load() -> Void {
    ModSettings.RegisterListenerToClass(this);
  }

  @if(!ModuleExists("ModSettingsModule"))
  public func Load() -> Void {}
}

public class MouseDriveTick extends DelayCallback {
  public let player: wref<PlayerPuppet>;

  public func Call() -> Void {
    if IsDefined(this.player) {
      this.player.MouseDriveUpdate();
    }
  }
}

@addField(PlayerPuppet)
private let mouseDriveSettings: ref<MouseDriveSettings>;

@wrapMethod(PlayerPuppet)
protected cb func OnGameAttached() -> Bool {
  let result: Bool = wrappedMethod();
  if !IsDefined(this.mouseDriveSettings) {
    this.mouseDriveSettings = new MouseDriveSettings();
    this.mouseDriveSettings.Load();
    this.MouseDriveSchedule(1.0);
  }
  return result;
}

// Never DelayCallbackNextFrame: asked for inside another one's call, the game doesn't run it.
@addMethod(PlayerPuppet)
private final func MouseDriveSchedule(delay: Float) -> Void {
  let tick: ref<MouseDriveTick> = new MouseDriveTick();
  tick.player = this;
  GameInstance.GetDelaySystem(this.GetGame()).DelayCallback(tick, delay, false);
}

@addMethod(PlayerPuppet)
public final func MouseDriveUpdate() -> Void {
  let vehicle: wref<VehicleObject> = GetMountedVehicle(this);
  if !IsDefined(vehicle) || !vehicle.IsPlayerDriver() {
    MouseDrive_Feed(null, 0, 0.0, 0, 1.0, 1.0, 0, 0.0, 1.0, 0.0, 1.0);
    this.MouseDriveSchedule(0.25);
    return;
  }
  let flags: Int32 = 0;
  // Only while just driving: with a weapon out the mouse aims.
  if this.GetPlayerStateMachineBlackboard().GetInt(GetAllBlackboardDefs().PlayerStateMachine.Vehicle) == EnumInt(gamePSMVehicle.Driving) && this.MouseDriveIsFree(vehicle) {
    flags = 1;
  }
  let look: Vector4 = GameInstance.GetCameraSystem(this.GetGame()).GetActiveCameraForward();
  let heading: Vector4 = vehicle.GetWorldForward();
  let view: Int32 = Equals(vehicle.GetCameraManager().GetActivePerspective(), vehicleCameraPerspective.FPP) ? 0 : 1;
  let aim: Float = view == 0 ? Cast<Float>(this.mouseDriveSettings.mouseDriveFirstPerson) / 100.0 : 1.0;
  // Along the vehicle, so backing up is negative.
  let speed: Float = Vector4.Dot(vehicle.GetLinearVelocity(), heading);
  MouseDrive_Feed(vehicle, flags, speed, EnumInt(this.mouseDriveSettings.mouseDriveKey), this.MouseDriveSensitivity(), aim, view, look.X, look.Y, heading.X, heading.Y);
  this.MouseDriveSchedule(0.001);
}

// The game's own slider: Settings, Controls, Steering Sensitivity. 0..1
@addMethod(PlayerPuppet)
private final func MouseDriveSensitivity() -> Float {
  let setting: ref<ConfigVarFloat> = GameInstance.GetSettingsSystem(this.GetGame()).GetVar(n"/controls/vehicle", n"SteeringSensitivity") as ConfigVarFloat;
  return IsDefined(setting) ? setting.GetValue() / 100.0 : 1.0;
}

// Nothing else wants the mouse or the wheel: no menu, no list open, no auto-drive, no scene.
@addMethod(PlayerPuppet)
private final func MouseDriveIsFree(vehicle: wref<VehicleObject>) -> Bool {
  if vehicle.IsPerformingSceneAnimation() {
    return false;
  }
  let system: ref<BlackboardSystem> = GameInstance.GetBlackboardSystem(this.GetGame());
  let drive: ref<IBlackboard> = system.Get(GetAllBlackboardDefs().UI_AutodriveData);
  if IsDefined(drive) && (drive.GetBool(GetAllBlackboardDefs().UI_AutodriveData.AutoDriveEnabled) || drive.GetBool(GetAllBlackboardDefs().UI_AutodriveData.AutoDriveDelamain)) {
    return false;
  }
  let menu: ref<IBlackboard> = system.Get(GetAllBlackboardDefs().UI_System);
  if IsDefined(menu) && menu.GetBool(GetAllBlackboardDefs().UI_System.IsInMenu) {
    return false;
  }
  let lists: ref<IBlackboard> = system.Get(GetAllBlackboardDefs().UIGameData);
  if IsDefined(lists) && (lists.GetBool(GetAllBlackboardDefs().UIGameData.Popup_Radio_IsShown) || lists.GetBool(GetAllBlackboardDefs().UIGameData.Popup_VehiclesManager_IsShown) || lists.GetBool(GetAllBlackboardDefs().UIGameData.Popup_CarColorPicker_IsShown)) {
    return false;
  }
  return true;
}
