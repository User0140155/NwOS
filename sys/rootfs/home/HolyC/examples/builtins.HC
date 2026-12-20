U0 main() {
    "Abs(-7)={}\n", Abs(0-7);
    "Sqrt(81)={}\n", ToI64(Sqrt(81));
    "Pow(2,10)={}\n", ToI64(Pow(2,10));
    "Sin(0)={}\n", ToI64(Sin(0));
    "Cos(0)={}\n", ToI64(Cos(0));
    "Min(3,9)={}\n", Min(3,9);
    "Max(3,9)={}\n", Max(3,9);
    "Clamp(20,0,10)={}\n", Clamp(20,0,10);
    "Sgn(-5)={}\n", Sgn(0-5);
    "Rand(10)={}\n", Rand(10);
    "ToI64(3.9)={}\n", ToI64(3.9);
    "ToBool(5)={}\n", ToI64(ToBool(5));
    "StrLen= {}\n", StrLen("HolyC");
    "StrCmp= {}\n", StrCmp("abc","abc");
    "StrEq= {}\n", ToI64(StrEq("abc","abc"));
    "StrNCmp={}\n", StrNCmp("abc","abd",2);
    "StrFind={}\n", StrFind("hello","lo");
    StrPrint("StrCat=", StrCat("Ho","lyC"), "\n");
}
main;
