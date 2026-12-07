using System.Text;

namespace TrainerApp;

// Minimal QR Code Version 4-L (33x33) encoder for ASCII/UTF-8 URLs up to 78 bytes, zero external dependencies.
internal static class QrCode
{
    public const int Size = 33; // Version 4: 17 + 4 * 4

    public static bool[,] Encode(string text)
    {
        var bytes = Encoding.UTF8.GetBytes(text);
        if (bytes.Length > 78) throw new ArgumentOutOfRangeException(nameof(text), "URL exceeds QR v4-L capacity (78 bytes).");

        // 1. Data codewords (80 bytes for v4-L): 0100 (byte mode) + 8-bit count + bytes + terminator + 0xEC/0x11 pad.
        var bits = new List<int>(800);
        void AddBits(int val, int len) { for (int i = len - 1; i >= 0; i--) bits.Add((val >> i) & 1); }
        AddBits(0b0100, 4);
        AddBits(bytes.Length, 8);
        foreach (byte b in bytes) AddBits(b, 8);
        for (int i = 0; i < 4 && bits.Count < 640; i++) bits.Add(0);
        while (bits.Count % 8 != 0) bits.Add(0);
        var data = new byte[80];
        for (int i = 0; i < bits.Count / 8; i++)
        {
            int v = 0;
            for (int b = 0; b < 8; b++) v = (v << 1) | bits[i * 8 + b];
            data[i] = (byte)v;
        }
        for (int i = bits.Count / 8, pad = 0; i < 80; i++, pad ^= 1) data[i] = pad == 0 ? (byte)0xEC : (byte)0x11;

        // 2. Reed-Solomon ECC (20 bytes over GF(256) with primitive polynomial 0x11D, 1 single block for v4-L).
        var ecc = ReedSolomon(data, 20);
        var allBits = new int[800];
        for (int i = 0; i < 100; i++)
        {
            byte cw = i < 80 ? data[i] : ecc[i - 80];
            for (int b = 0; b < 8; b++) allBits[i * 8 + b] = (cw >> (7 - b)) & 1;
        }

        // 3. Base function patterns + reserved mask areas.
        var mod = new bool[Size, Size];
        var isFunc = new bool[Size, Size];
        void SetFunc(int x, int y, bool dark) { mod[x, y] = dark; isFunc[x, y] = true; }

        void Finder(int ox, int oy)
        {
            for (int dy = -1; dy <= 7; dy++)
                for (int dx = -1; dx <= 7; dx++)
                {
                    int x = ox + dx, y = oy + dy;
                    if (x < 0 || x >= Size || y < 0 || y >= Size) continue;
                    bool dark = dx >= 0 && dx <= 6 && dy >= 0 && dy <= 6
                        && (dx == 0 || dx == 6 || dy == 0 || dy == 6 || (dx >= 2 && dx <= 4 && dy >= 2 && dy <= 4));
                    SetFunc(x, y, dark);
                }
        }
        Finder(0, 0);
        Finder(Size - 7, 0);
        Finder(0, Size - 7);

        // Alignment pattern for v4 at (26, 26).
        for (int dy = -2; dy <= 2; dy++)
            for (int dx = -2; dx <= 2; dx++)
                SetFunc(26 + dx, 26 + dy, Math.Max(Math.Abs(dx), Math.Abs(dy)) != 1);

        // Timing patterns.
        for (int i = 8; i < Size - 8; i++)
        {
            if (!isFunc[i, 6]) SetFunc(i, 6, i % 2 == 0);
            if (!isFunc[6, i]) SetFunc(6, i, i % 2 == 0);
        }

        // Dark module and format reservation.
        SetFunc(8, Size - 8, true);
        for (int i = 0; i <= 8; i++)
        {
            if (i < Size && !isFunc[8, i]) SetFunc(8, i, false);
            if (i < Size && !isFunc[i, 8]) SetFunc(i, 8, false);
        }
        for (int i = 0; i < 8; i++) SetFunc(Size - 1 - i, 8, false);
        for (int i = 0; i < 7; i++) SetFunc(8, Size - 1 - i, false);

        // 4. Zigzag data placement.
        int bitIdx = 0;
        for (int right = Size - 1; right >= 1; right -= 2)
        {
            if (right == 6) right = 5;
            bool upward = ((Size - 1 - right) / 2) % 2 == 0;
            for (int vert = 0; vert < Size; vert++)
            {
                int y = upward ? Size - 1 - vert : vert;
                for (int j = 0; j < 2; j++)
                {
                    int x = right - j;
                    if (isFunc[x, y]) continue;
                    mod[x, y] = bitIdx < allBits.Length && allBits[bitIdx++] != 0;
                }
            }
        }

        // 5. Pick lowest-penalty mask among masks 0..7 and write BCH format bits (ECC L = 01).
        bool[,]? best = null;
        int bestScore = int.MaxValue;
        for (int mask = 0; mask < 8; mask++)
        {
            var m = (bool[,])mod.Clone();
            for (int y = 0; y < Size; y++)
                for (int x = 0; x < Size; x++)
                    if (!isFunc[x, y] && MaskBit(mask, x, y)) m[x, y] = !m[x, y];
            WriteFormatBits(m, mask);
            int score = Penalty(m);
            if (score < bestScore) { bestScore = score; best = m; }
        }
        return best!;
    }

    static bool MaskBit(int mask, int x, int y) => mask switch
    {
        0 => (x + y) % 2 == 0,
        1 => y % 2 == 0,
        2 => x % 3 == 0,
        3 => (x + y) % 3 == 0,
        4 => (y / 2 + x / 3) % 2 == 0,
        5 => x * y % 2 + x * y % 3 == 0,
        6 => (x * y % 2 + x * y % 3) % 2 == 0,
        _ => ((x + y) % 2 + x * y % 3) % 2 == 0,
    };

    static void WriteFormatBits(bool[,] m, int mask)
    {
        int data = (0b01 << 3) | mask; // ECC level L = 01
        int rem = data;
        for (int i = 0; i < 10; i++) rem = (rem << 1) ^ (((rem >> 9) & 1) * 0x537);
        int bits = ((data << 10) | rem) ^ 0x5412;
        bool Bit(int i) => ((bits >> i) & 1) != 0;

        for (int i = 0; i <= 5; i++) m[8, i] = Bit(i);
        m[8, 7] = Bit(6);
        m[8, 8] = Bit(7);
        m[7, 8] = Bit(8);
        for (int i = 9; i < 15; i++) m[14 - i, 8] = Bit(i);

        for (int i = 0; i < 8; i++) m[Size - 1 - i, 8] = Bit(i);
        for (int i = 8; i < 15; i++) m[8, Size - 15 + i] = Bit(i);
    }

    static int Penalty(bool[,] m)
    {
        int p = 0;
        for (int y = 0; y < Size; y++)
        {
            int runH = 1, runV = 1;
            for (int x = 1; x < Size; x++)
            {
                if (m[x, y] == m[x - 1, y]) { if (++runH == 5) p += 3; else if (runH > 5) p++; } else runH = 1;
                if (m[y, x] == m[y, x - 1]) { if (++runV == 5) p += 3; else if (runV > 5) p++; } else runV = 1;
            }
        }
        return p;
    }

    static byte[] ReedSolomon(byte[] data, int degree)
    {
        static byte Mul(byte a, byte b)
        {
            int r = 0, x = a;
            for (int i = 7; i >= 0; i--)
            {
                r = (r << 1) ^ ((r >> 7) * 0x11D);
                if (((b >> i) & 1) != 0) r ^= x;
            }
            return (byte)r;
        }
        var gen = new byte[degree];
        gen[degree - 1] = 1;
        byte root = 1;
        for (int i = 0; i < degree; i++)
        {
            for (int j = 0; j < degree; j++)
                gen[j] = (byte)(Mul(gen[j], root) ^ (j + 1 < degree ? gen[j + 1] : 0));
            root = Mul(root, 2);
        }
        var res = new byte[degree];
        foreach (byte b in data)
        {
            byte factor = (byte)(b ^ res[0]);
            Array.Copy(res, 1, res, 0, degree - 1);
            res[degree - 1] = 0;
            for (int j = 0; j < degree; j++) res[j] ^= Mul(gen[j], factor);
        }
        return res;
    }
}
