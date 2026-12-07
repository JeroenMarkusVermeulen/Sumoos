using System.IO.Ports;
using System.Net.Sockets;
using System.Text;

namespace Sumoos.Controller.Input;

// The controller is either a USB serial port ("COM13") or the Wi-Fi Carrier ("tcp:192.168.0.50:5000").
// Both deliver the same ASCII lines (DRIVE,l,r / ARM / STOP).
public sealed class ArduinoInput : IDisposable
{
    private readonly SerialPort? port;
    private readonly TcpClient? tcp;
    private readonly string? host;
    private readonly int tcpPort;
    private readonly ControllerFrameReader frames = new();
    private readonly byte[] buffer = new byte[2048];

    public ArduinoInput(string name, int baud)
    {
        if (name.StartsWith("tcp:", StringComparison.OrdinalIgnoreCase))
        {
            var parts = name[4..].Split(':');
            if (parts.Length != 2 || parts[0].Length == 0 || !int.TryParse(parts[1], out tcpPort) || tcpPort is < 1 or > 65535)
                throw new ArgumentException("Use tcp:<host>:<port>, for example tcp:192.168.0.50:5000.");
            host = parts[0];
            tcp = new TcpClient { NoDelay = true };
        }
        else port = new SerialPort(name, baud);
    }

    public static string[] GetPortNames() => SerialPort.GetPortNames();

    public void Open()
    {
        if (port is not null) { port.Open(); Clear(); return; }
        if (!tcp!.ConnectAsync(host!, tcpPort).Wait(2000)) throw new IOException("Carrier did not answer on Wi-Fi.");
        tcp.GetStream().WriteByte((byte)'\n');   // the Carrier's WiFiNINA stack only notices a client after it sent something
        Clear();
    }

    public void Clear()
    {
        frames.Reset();
        if (port is not null) port.DiscardInBuffer();
        else { var stream = tcp!.GetStream(); while (stream.DataAvailable) stream.Read(buffer, 0, buffer.Length); }
    }

    private string ReadText()
    {
        if (port is not null)
        {
            if (port.BytesToRead > 1024)
            {
                Clear();
                throw new InvalidDataException("Controller input backlog discarded.");
            }
            return port.ReadExisting();
        }
        var stream = tcp!.GetStream();
        var text = new StringBuilder();
        while (stream.DataAvailable)
        {
            var n = stream.Read(buffer, 0, buffer.Length);
            if (n == 0) break;
            text.Append(Encoding.ASCII.GetString(buffer, 0, n));
            if (text.Length > 1024)
            {
                Clear();
                throw new InvalidDataException("Controller input backlog discarded.");
            }
        }
        // a closed connection (Carrier off or out of Wi-Fi range) must not look like "no input yet"
        if (text.Length == 0 && tcp.Client.Poll(0, SelectMode.SelectRead) && tcp.Client.Available == 0)
            throw new IOException("Carrier disconnected.");
        return text.ToString();
    }

    public IReadOnlyList<string> Read() => frames.Append(ReadText());

    public void Dispose() { port?.Dispose(); tcp?.Dispose(); }
}

public sealed class ControllerFrameReader
{
    private readonly StringBuilder pending = new();
    private bool discard;

    public IReadOnlyList<string> Append(string text)
    {
        var lines = new List<string>();
        var overflow = false;
        foreach (var c in text)
        {
            if (c == '\n')
            {
                if (!discard)
                {
                    var line = pending.ToString();
                    if (line.EndsWith('\r')) line = line[..^1];
                    if (line.Length > 64) overflow = true;
                    else lines.Add(line);
                }
                discard = false;
                pending.Clear();
            }
            else if (!discard)
            {
                if (pending.Length < 65) pending.Append(c); // allow a trailing CR
                else
                {
                    pending.Clear();
                    discard = true;
                    overflow = true;
                }
            }
        }
        if (overflow)
        {
            pending.Clear();
            discard = discard || (text.Length > 0 && text[^1] != '\n');
            throw new InvalidDataException("Oversized controller frame discarded.");
        }
        return lines;
    }

    public void Reset()
    {
        pending.Clear();
        discard = false;
    }
}
