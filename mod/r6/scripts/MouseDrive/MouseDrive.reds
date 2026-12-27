// MouseDrive 0.1 - tells the plugin when the mouse may steer.
// The steering itself is in red4ext/plugins/MouseDrive/MouseDrive.dll.

// flags: 1 = the mouse may steer, 2 = A and D may be eased, 4 = ease them
// returns: 1 = steering with the mouse right now
public static native func MouseDrive_Feed(vehicle: wref<VehicleObject>, flags: Int32, speed: Float, key: Int32, sensitivity: Float, calm: Float) -> Int32;

public class MouseDriveSettings extends IScriptable {
  @runtimeProperty("ModSettings.mod", "MouseDrive")
  @runtimeProperty("ModSettings.category", "Mouse steering")
  @runtimeProperty("ModSettings.displayName", "Hold to steer")
  @runtimeProperty("ModSettings.description", "Hold this while driving to steer with the mouse. It does nothing while a weapon is out.")
  public let mouseDriveKey: EInputKey = EInputKey.IK_LeftMouse;

  @runtimeProperty("ModSettings.mod", "MouseDrive")
  @runtimeProperty("ModSettings.category", "Mouse steering")
  @runtimeProperty("ModSettings.displayName", "Sensitivity")
  @runtimeProperty("ModSettings.description", "How far the wheels turn for the same hand movement.")
  @runtimeProperty("ModSettings.step", "0.05")
  @runtimeProperty("ModSettings.min", "0.2")
  @runtimeProperty("ModSettings.max", "4.0")
  public let mouseDriveSensitivity: Float = 1.0;

  @runtimeProperty("ModSettings.mod", "MouseDrive")
  @runtimeProperty("ModSettings.category", "Mouse steering")
  @runtimeProperty("ModSettings.displayName", "Calmer at speed")
  @runtimeProperty("ModSettings.description", "How much gentler steering gets as you go faster. 0 is the same at any speed.")
  @runtimeProperty("ModSettings.step", "0.1")
  @runtimeProperty("ModSettings.min", "0.0")
  @runtimeProperty("ModSettings.max", "2.0")
  public let mouseDriveCalm: Float = 1.0;

  @runtimeProperty("ModSettings.mod", "MouseDrive")
  @runtimeProperty("ModSettings.category", "Mouse steering")
  @runtimeProperty("ModSettings.displayName", "Center the camera")
  @runtimeProperty("ModSettings.description", "Bring the camera behind the vehicle when mouse steering starts.")
  public let mouseDriveCamera: Bool = true;

  @runtimeProperty("ModSettings.mod", "MouseDrive")
  @runtimeProperty("ModSettings.category", "Keyboard steering")
  @runtimeProperty("ModSettings.displayName", "Smooth left and right keys")
  @runtimeProperty("ModSettings.description", "Tap to nudge, hold to turn further. Also works in vehicle combat.")
  public let mouseDriveSmoothKeys: Bool = true;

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

@addField(PlayerPuppet)
private let mouseDriveSteering: Bool;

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

@addMethod(PlayerPuppet)
private final func MouseDriveSchedule(delay: Float) -> Void {
  let tick: ref<MouseDriveTick> = new MouseDriveTick();
  tick.player = this;
  GameInstance.GetDelaySystem(this.GetGame()).DelayCallback(tick, delay, false);
}

@addMethod(PlayerPuppet)
public final func MouseDriveUpdate() -> Void {
  let settings: ref<MouseDriveSettings> = this.mouseDriveSettings;
  let vehicle: wref<VehicleObject> = GetMountedVehicle(this);
  if !IsDefined(vehicle) || !vehicle.IsPlayerDriver() {
    MouseDrive_Feed(null, 0, 0.0, 0, 1.0, 1.0);
    this.mouseDriveSteering = false;
    this.MouseDriveSchedule(0.25);
    return;
  }
  let flags: Int32 = 0;
  if this.MouseDriveIsFree(vehicle) {
    let state: Int32 = this.GetPlayerStateMachineBlackboard().GetInt(GetAllBlackboardDefs().PlayerStateMachine.Vehicle);
    // Only while just driving: with a weapon out the mouse aims.
    if state == EnumInt(gamePSMVehicle.Driving) {
      flags += 1;
    }
    flags += 2;
  }
  if settings.mouseDriveSmoothKeys {
    flags += 4;
  }
  let steering: Bool = MouseDrive_Feed(vehicle, flags, vehicle.GetCurrentSpeed(), EnumInt(settings.mouseDriveKey), settings.mouseDriveSensitivity, settings.mouseDriveCalm) % 2 == 1;
  if steering && !this.mouseDriveSteering && settings.mouseDriveCamera {
    if Equals(vehicle.GetCameraManager().GetActivePerspective(), vehicleCameraPerspective.FPP) {
      this.QueueEvent(new vehicleCameraResetEvent());
    } else {
      this.QueueEvent(new vehicleRequestTPPCameraSoftResetEvent());
    }
  }
  this.mouseDriveSteering = steering;
  this.MouseDriveSchedule(0.05);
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
