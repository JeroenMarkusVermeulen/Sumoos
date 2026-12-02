using System.IO.Ports;

namespace Sumoos.Controller.Communication;

internal sealed class ZumoUsb(string name, int baud) : IDisposable
{
    private readonly SerialPort port = new(name, baud)
    {
        DtrEnable = true, // Assert the CDC connection on the ATmega32U4.
        NewLine = "\n",
        WriteTimeout = 100
    };

    public void Open()
    {
        port.Open();
        port.WriteLine(""); // End any partial command left by the previous connection.
        Send(false, 0, 0);
    }

    public string Send(bool armed, int left, int right)
    {
        var line = armed && (left != 0 || right != 0) ? $"DRIVE,{left},{right}" : "STOP";
        port.WriteLine(line);
        return line;
    }

    public void Dispose() => port.Dispose();
}
