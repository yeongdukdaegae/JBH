// C# 하위 언어 시험 (EXE 만 · jdh 가 NativeAOT 로 DLL 을 만듦)
namespace Game.Tools;

public static class Calc
{
    [JbExport] public static int Add(int a, int b) => a + b;
    [JbExport] public static double Half(double x) => x / 2;
    [JbExport] public static string Hello(string n) => "cs " + n + " " + n.Length;
    [JbExport] public static bool Odd(int n) => n % 2 != 0;
    [JbExport] public static int Boom(int n) => throw new InvalidOperationException("일부러 " + n);
    static int hidden = 0;   // [JbExport] 없음 → 안 보임
}
