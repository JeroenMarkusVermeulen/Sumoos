using System.Collections.ObjectModel;
using System.ComponentModel;
using Sumoos.Controller.Communication;
using Sumoos.Controller.Services;
namespace Sumoos.Dashboard.ViewModels;

public sealed class DashboardViewModel : INotifyPropertyChanged
{
    public event PropertyChangedEventHandler? PropertyChanged;
    public GatewaySnapshot State { get; private set; } = GatewaySnapshot.Idle;
    public ObservableCollection<LogEntry> Logs { get; } = new();
    private OperatingMode selectedMode;
    private OperatingMode CurrentMode => State.Running ? State.Mode : selectedMode;
    private bool Live => CurrentMode is OperatingMode.LivePi or OperatingMode.LiveMkr;
    private bool DirectUsb => CurrentMode == OperatingMode.DirectUsb;
    public string SerialPortLabel => DirectUsb ? "ZUMO USB PORT" : "ARDUINO USB PORT";
    public string UsbStatusLabel => DirectUsb ? "ZUMO USB" : "CONTROLLER USB";
    public string PadTitle => DirectUsb ? "Robot controls" : "Simulation pad";
    public string ArmLabel => DirectUsb ? "Arm robot" : "Arm simulation";
    public bool CanArmFromPad => !DirectUsb || State is { Running: true, SerialConnected: true };
    public string WriteDetails => DirectUsb
        ? "USB writes confirm that Windows accepted the command. Verify motion on the Zumo."
        : "MQTT writes confirm socket output only. Robot feedback reports simulated state, never physical movement.";
    public string ConnectionNote => DirectUsb ? "ROBOT WATCHDOG REQUIRED" : "LOCAL NETWORK  •  ROBOT WATCHDOG REQUIRED";
    public string Mode => CurrentMode switch
    {
        OperatingMode.OfflineSimulation => "OFFLINE SIMULATION",
        OperatingMode.DockerSimulation => "DOCKER MQTT SIMULATION",
        OperatingMode.DirectUsb => "DIRECT USB",
        _ => "LIVE HARDWARE"
    };
    public string ModeSetup => CurrentMode switch
    {
        OperatingMode.OfflineSimulation => "On-screen controller. Runs locally without a broker or bridge.",
        OperatingMode.DockerSimulation => "On-screen controller and Docker MQTT robot simulator.",
        OperatingMode.LivePi => "MKR handheld over USB. Raspberry Pi to Zumo 32U4 over USB.",
        OperatingMode.DirectUsb => "Connect the Zumo to this PC by USB, then select its COM port.",
        _ => "MKR handheld over USB. MKR Wi-Fi bridge to Zumo 32U4 over UART."
    };
    public string ConnectionPath => CurrentMode switch
    {
        OperatingMode.OfflineSimulation => "ON-SCREEN PAD  →  LOCAL SIMULATION",
        OperatingMode.DockerSimulation => "ON-SCREEN PAD  →  MQTT  →  DOCKER SIMULATOR",
        OperatingMode.DirectUsb => "ON-SCREEN PAD  →  ZUMO USB",
        OperatingMode.LivePi => "MKR USB  →  .NET GATEWAY  →  MQTT  →  PI BRIDGE  →  ZUMO USB",
        _ => "MKR USB  →  .NET GATEWAY  →  MQTT  →  MKR BRIDGE  →  ZUMO UART"
    };
    public string Broker => CurrentMode == OperatingMode.OfflineSimulation || DirectUsb ? "Not used"
        : State.BrokerConnected ? "Connected" : "Disconnected";
    public string Controller => !Live && !DirectUsb ? "Not used" : State.SerialConnected ? "Connected" : "Disconnected";
    public string FeedbackSource => CurrentMode switch
    {
        OperatingMode.DockerSimulation => "Simulated robot feedback",
        OperatingMode.LivePi => "Raspberry Pi bridge feedback",
        _ => "Robot feedback"
    };
    public string RobotState => CurrentMode switch
    {
        OperatingMode.OfflineSimulation => "Not used",
        OperatingMode.LiveMkr => "Unavailable",
        OperatingMode.DirectUsb => "Unavailable",
        _ when !State.BrokerConnected => "Disconnected",
        _ => State.Feedback.State switch
        {
            FeedbackState.Ready => "Robot ready",
            FeedbackState.Stale => "Feedback stale",
            FeedbackState.NotReady => "Robot not ready",
            _ => "Waiting for robot"
        }
    };
    public string FeedbackDetails
    {
        get
        {
            if (DirectUsb) return "The Zumo USB firmware does not report motor values.";
            var report = State.Feedback.Report;
            var age = State.Feedback.AgeMs is { } milliseconds ? $"{milliseconds} ms" : "Unavailable";
            var sequence = report is { Sequence: > 0 } ? report.Sequence.ToString() : "Unavailable";
            return $"{RobotState} · Age {age}\nRobot ID {report?.RobotId ?? "Unavailable"} · Last accepted sequence {sequence}\n"
                + $"Reported left {Motor(report?.Left)} · right {Motor(report?.Right)}\nStop reason {report?.Reason ?? "Unavailable"}";
        }
    }
    private static string Motor(int? value) => value is { } percent ? $"{percent:+0;-0;0}%" : "Unavailable";
    public string Armed => State.Armed ? "ARMED" : "DISARMED";
    public string InputAge => State.Running && State.InputAgeMs is { } age ? $"Last input {age} ms ago" : "No input";
    public string Left => $"{State.Left:+0;-0;0}%";
    public string Right => $"{State.Right:+0;-0;0}%";
    public int LeftMagnitude => Math.Abs(State.Left);
    public int RightMagnitude => Math.Abs(State.Right);
    public string CountLabel => CurrentMode switch
    {
        OperatingMode.OfflineSimulation => "SIMULATED FRAMES",
        OperatingMode.DirectUsb => "USB WRITES",
        _ => "MQTT WRITES"
    };
    public void SelectMode(OperatingMode mode)
    {
        selectedMode = mode;
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(null));
    }
    public void Update(GatewaySnapshot state)
    {
        State = state;
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(null));
    }
    public void Add(LogEntry entry)
    {
        Logs.Insert(0, entry);
        if (Logs.Count > 500) Logs.RemoveAt(Logs.Count - 1);
    }
}
