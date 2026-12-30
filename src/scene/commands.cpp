#include "commands.h"
#include <algorithm>
#include <cmath>

namespace cmds {
namespace {
using U = std::u32string;

U decode(const std::string& s) {   // utf-8 → символы, в нижнем регистре, ё → е
  U o;
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i]; char32_t cp = c; int n = 1;
    if (c >= 0xF0) cp = c & 7, n = 4; else if (c >= 0xE0) cp = c & 15, n = 3; else if (c >= 0xC0) cp = c & 31, n = 2;
    for (int k = 1; k < n && i + k < s.size(); k++) cp = cp << 6 | (s[i + k] & 63);
    i += n;
    if (cp >= 'A' && cp <= 'Z') cp += 32; else if (cp >= 0x410 && cp <= 0x42F) cp += 32; else if (cp == 0x401 || cp == 0x451) cp = 0x435;
    o += cp;
  }
  return o;
}
std::string encode(const U& s) {
  std::string o;
  for (char32_t c : s) {
    if (c < 0x80) o += (char)c; else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
    else { o += (char)(0xF0 | c >> 18); o += (char)(0x80 | (c >> 12 & 63)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
  }
  return o;
}
bool letter(char32_t c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || (c >= 0x430 && c <= 0x44F); }
std::vector<U> split(const U& s) {
  std::vector<U> t; U cur;
  for (char32_t c : s) {
    if (letter(c)) cur += c;
    else { if (!cur.empty()) t.push_back(cur), cur.clear(); if (c == ',' || c == '.' || c == ';' || c == '!' || c == '?' || c == '\n') t.push_back(U","); }
  }
  if (!cur.empty()) t.push_back(cur);
  return t;
}

// ---------------- словарь ----------------
// pat: начала слов через пробел; «=слово» — только целиком. arg: фраза, имя жеста или направление; x: вид прыжка или угол
struct W { const char* pat; Type type; const char* arg; int x; };
const W WORDS[] = {
  // ---- остановиться и встать
  {"стой", Stop, "", 0}, {"=стоп", Stop, "", 0}, {"стоять", Stop, "", 0}, {"останов", Stop, "", 0}, {"=хватит", Stop, "", 0}, {"замри", Stop, "", 0}, {"замер", Stop, "", 0}, {"отставить", Stop, "", 0},
  {"перестан", Stop, "", 0}, {"прекрат", Stop, "", 0}, {"отмен", Stop, "", 0}, {"заверши", Stop, "", 0}, {"stop", Stop, "", 0}, {"halt", Stop, "", 0}, {"freeze", Stop, "", 0}, {"cancel", Stop, "", 0}, {"=idle", Stop, "", 0},
  {"встань", StandUp, "", 0}, {"встаньте", StandUp, "", 0}, {"вставай", StandUp, "", 0}, {"=встать", StandUp, "", 0}, {"поднимись", StandUp, "", 0}, {"подъем", StandUp, "", 0}, {"проснись", StandUp, "", 0}, {"очнись", StandUp, "", 0},
  {"выпрямись", StandUp, "", 0}, {"stand up", StandUp, "", 0}, {"get up", StandUp, "", 0}, {"wake", StandUp, "", 0}, {"=stand", StandUp, "", 0},
  {"жди", Wait, "", 0}, {"подожд", Wait, "", 0}, {"пауза", Wait, "", 0}, {"wait", Wait, "", 0}, {"pause", Wait, "", 0},
  // ---- прыжки
  {"перепрыг", Jump, "", JumpOver}, {"перепрыж", Jump, "", JumpOver}, {"перескоч", Jump, "", JumpOver}, {"перескак", Jump, "", JumpOver}, {"перемахн", Jump, "", JumpOver}, {"перелез", Jump, "", JumpOver}, {"преодолей", Jump, "", JumpOver},
  {"jump over", Jump, "", JumpOver}, {"leap over", Jump, "", JumpOver}, {"hop over", Jump, "", JumpOver}, {"vault", Jump, "", JumpOver},
  {"запрыг", Jump, "", JumpOnto}, {"запрыж", Jump, "", JumpOnto}, {"вспрыг", Jump, "", JumpOnto}, {"вскоч", Jump, "", JumpOnto}, {"заскоч", Jump, "", JumpOnto}, {"взберись", Jump, "", JumpOnto}, {"взбирайся", Jump, "", JumpOnto}, {"jump on", Jump, "", JumpOnto}, {"hop on", Jump, "", JumpOnto},
  {"спрыг", Jump, "", JumpOff}, {"спрыж", Jump, "", JumpOff}, {"соскоч", Jump, "", JumpOff}, {"слезь", Jump, "", JumpOff}, {"слезай", Jump, "", JumpOff}, {"jump off", Jump, "", JumpOff}, {"jump down", Jump, "", JumpOff},
  {"отпрыг", Jump, "", JumpBack}, {"отпрыж", Jump, "", JumpBack}, {"отскоч", Jump, "", JumpBack}, {"отскак", Jump, "", JumpBack}, {"dodge", Jump, "", JumpBack},
  {"подпрыг", Jump, "", JumpUp}, {"подпрыж", Jump, "", JumpUp}, {"попрыг", Jump, "", JumpUp}, {"подскоч", Jump, "", JumpUp}, {"подскак", Jump, "", JumpUp},
  {"прыг", Jump, "", JumpAuto}, {"прыж", Jump, "", JumpAuto}, {"выпрыг", Jump, "", JumpAuto}, {"напрыг", Jump, "", JumpAuto}, {"допрыг", Jump, "", JumpForward}, {"впрыг", Jump, "", JumpForward},
  {"скакни", Jump, "", JumpAuto}, {"скачи", Jump, "", JumpAuto}, {"скакать", Jump, "", JumpAuto}, {"сигани", Jump, "", JumpAuto}, {"сигай", Jump, "", JumpAuto}, {"jump", Jump, "", JumpAuto}, {"hop", Jump, "", JumpAuto}, {"leap", Jump, "", JumpAuto},
  // ---- куда-то идти
  {"подойди", Goto, "", 0}, {"подойти", Goto, "", 0}, {"подходи", Goto, "", 0}, {"подбег", Goto, "run", 0}, {"подбеж", Goto, "run", 0}, {"приблиз", Goto, "", 0}, {"подползи", Goto, "", 0}, {"подлети", Goto, "", 0}, {"подплыви", Goto, "", 0},
  {"приди", Goto, "", 0}, {"приходи", Goto, "", 0}, {"прийди", Goto, "", 0}, {"придти", Goto, "", 0}, {"прийти", Goto, "", 0}, {"прибеги", Goto, "run", 0}, {"прибежать", Goto, "run", 0}, {"найди", Goto, "", 0}, {"доберись", Goto, "", 0}, {"доберись до", Goto, "", 0},
  {"дойди", Goto, "", 0}, {"добеги", Goto, "run", 0}, {"come", Goto, "", 0}, {"approach", Goto, "", 0},
  {"=ко =мне", Goto, "@me", 0}, {"=к =нам", Goto, "@me", 0}, {"сюда", Goto, "@me", 0}, {"come here", Goto, "@me", 0}, {"come to me", Goto, "@me", 0}, {"=here", Goto, "@me", 0},
  {"следуй", Follow, "", 0}, {"следовать", Follow, "", 0}, {"преследуй", Follow, "", 0}, {"догоняй", Follow, "run", 0}, {"догони", Follow, "run", 0}, {"сопровождай", Follow, "", 0}, {"за мной", Follow, "@me", 0}, {"follow", Follow, "", 0}, {"chase", Follow, "run", 0},
  {"отойди", Away, "", 0}, {"отойти", Away, "", 0}, {"отходи", Away, "", 0}, {"отступ", Away, "", 0}, {"отбеги", Away, "run", 0}, {"отбеж", Away, "run", 0}, {"уйди", Away, "", 0}, {"уходи", Away, "", 0}, {"уйти", Away, "", 0},
  {"убег", Away, "run", 0}, {"убеж", Away, "run", 0}, {"спасай", Away, "run", 0}, {"удирай", Away, "run", 0}, {"проваливай", Away, "run", 0}, {"retreat", Away, "", 0}, {"flee", Away, "run", 0}, {"run away", Away, "run", 0}, {"go away", Away, "", 0}, {"escape", Away, "run", 0},
  {"обойди", Around, "", 0}, {"обойти", Around, "", 0}, {"обходи", Around, "", 0}, {"обеги", Around, "run", 0}, {"оббеги", Around, "run", 0}, {"обежать", Around, "run", 0}, {"по кругу", Around, "", 0}, {"кругами", Around, "", 0}, {"вокруг", Around, "", 0}, {"circle", Around, "", 0}, {"go around", Around, "", 0},
  {"гуляй", Wander, "", 0}, {"погуляй", Wander, "", 0}, {"прогуляй", Wander, "", 0}, {"гулять", Wander, "", 0}, {"броди", Wander, "", 0}, {"поброди", Wander, "", 0}, {"патрулир", Wander, "", 0}, {"wander", Wander, "", 0}, {"roam", Wander, "", 0}, {"patrol", Wander, "", 0},
  // ---- ходьба и бег
  {"иди", Move, "", 0}, {"идти", Move, "", 0}, {"идем", Move, "", 0}, {"идет", Move, "", 0}, {"идут", Move, "", 0}, {"иду", Move, "", 0}, {"ходи", Move, "", 0}, {"ходь", Move, "", 0}, {"ходить", Move, "", 0}, {"пойди", Move, "", 0}, {"пойти", Move, "", 0}, {"пошел", Move, "", 0}, {"пошла", Move, "", 0}, {"пошли", Move, "", 0}, {"поди", Move, "", 0},
  {"сходи", Move, "", 0}, {"пройди", Move, "", 0}, {"пройтись", Move, "", 0}, {"проходи", Move, "", 0}, {"перейди", Move, "", 0}, {"переходи", Move, "", 0}, {"зайди", Move, "", 0}, {"заходи", Move, "", 0}, {"войди", Move, "", 0}, {"входи", Move, "", 0}, {"выйди", Move, "", 0}, {"выходи", Move, "", 0},
  {"шагай", Move, "", 0}, {"шагать", Move, "", 0}, {"шагни", Move, "step", 0}, {"топай", Move, "", 0}, {"ступай", Move, "", 0}, {"двигай", Move, "", 0}, {"двигайся", Move, "", 0}, {"подвинься", Move, "step", 0}, {"пододвинься", Move, "step", 0}, {"марш", Move, "", 0}, {"подход", Goto, "", 0},
  {"walk", Move, "", 0}, {"=go", Move, "", 0}, {"move", Move, "", 0}, {"step", Move, "step", 0},
  {"беги", Move, "run", 0}, {"бежать", Move, "run", 0}, {"бежи", Move, "run", 0}, {"бежа", Move, "run", 0}, {"бегай", Move, "run", 0}, {"бегать", Move, "run", 0}, {"бегу", Move, "run", 0}, {"=бег", Move, "run", 0}, {"бегом", Move, "run", 0}, {"побег", Move, "run", 0}, {"побеж", Move, "run", 0},
  {"пробеги", Move, "run", 0}, {"пробеж", Move, "run", 0}, {"перебеги", Move, "run", 0}, {"забеги", Move, "run", 0}, {"выбеги", Move, "run", 0}, {"мчи", Move, "run", 0}, {"несись", Move, "run", 0}, {"рвани", Move, "run", 0}, {"гони", Move, "run", 0}, {"спринт", Move, "run", 0}, {"галоп", Move, "run", 0},
  {"run", Move, "run", 0}, {"sprint", Move, "run", 0}, {"dash", Move, "run", 0}, {"rush", Move, "run", 0},
  // ---- повороты и взгляд
  {"повернись", Turn, "", 0}, {"повернуться", Turn, "", 0}, {"поверни", Turn, "", 0}, {"поворачивайся", Turn, "", 0}, {"поворот", Turn, "", 0}, {"turn", Turn, "", 0}, {"rotate", Turn, "", 0}, {"face", Look, "", 0},
  {"развернись", Turn, "", 180}, {"разворот", Turn, "", 180}, {"разворачивайся", Turn, "", 180}, {"обернись", Turn, "", 180}, {"кругом", Turn, "", 180}, {"turn around", Turn, "", 180},
  {"смотри", Look, "", 0}, {"посмотри", Look, "", 0}, {"взгляни", Look, "", 0}, {"гляди", Look, "", 0}, {"глянь", Look, "", 0}, {"look", Look, "", 0}, {"look at", Look, "", 0},
  // ---- действия AutoAnim
  {"танц", Pose, "танцует", 0}, {"танец", Pose, "танцует", 0}, {"потанц", Pose, "танцует", 0}, {"станц", Pose, "танцует", 0}, {"затанц", Pose, "танцует", 0}, {"пляс", Pose, "танцует", 0}, {"пляш", Pose, "танцует", 0}, {"сплясат", Pose, "танцует", 0}, {"спляш", Pose, "танцует", 0}, {"диско", Pose, "танцует", 0}, {"вальс", Pose, "танцует", 0}, {"тусуй", Pose, "танцует", 0}, {"dance", Pose, "танцует", 0}, {"boogie", Pose, "танцует", 0},
  {"маши", Pose, "машет рукой", 0}, {"махни", Pose, "машет рукой", 0}, {"помаши", Pose, "машет рукой", 0}, {"помахай", Pose, "машет рукой", 0}, {"махай", Pose, "машет рукой", 0}, {"махать", Pose, "машет рукой", 0}, {"махнуть", Pose, "машет рукой", 0}, {"машет", Pose, "машет рукой", 0}, {"привет", Pose, "машет рукой", 0}, {"поприветст", Pose, "машет рукой", 0}, {"поздоров", Pose, "машет рукой", 0}, {"здоров", Pose, "машет рукой", 0}, {"здравств", Pose, "машет рукой", 0}, {"попрощ", Pose, "машет рукой", 0}, {"прощай", Pose, "машет рукой", 0}, {"wave", Pose, "машет рукой", 0}, {"hello", Pose, "машет рукой", 0}, {"=hi", Pose, "машет рукой", 0}, {"bye", Pose, "машет рукой", 0}, {"greet", Pose, "машет рукой", 0},
  {"сядь", Pose, "садится", 0}, {"сиди", Pose, "садится", 0}, {"садись", Pose, "садится", 0}, {"сесть", Pose, "садится", 0}, {"=сел", Pose, "садится", 0}, {"посиди", Pose, "садится", 0}, {"присаживайся", Pose, "садится", 0}, {"отдохни", Pose, "садится", 0}, {"отдыхай", Pose, "садится", 0}, {"sit", Pose, "садится", 0}, {"rest", Pose, "садится", 0}, {"relax", Pose, "садится", 0},
  {"=спи", Pose, "спит", 0}, {"спите", Pose, "спит", 0}, {"спать", Pose, "спит", 0}, {"поспи", Pose, "спит", 0}, {"усни", Pose, "спит", 0}, {"засни", Pose, "спит", 0}, {"засыпай", Pose, "спит", 0}, {"уснуть", Pose, "спит", 0}, {"ляг", Pose, "спит", 0}, {"лечь", Pose, "спит", 0}, {"ложись", Pose, "спит", 0}, {"лежи", Pose, "спит", 0}, {"полежи", Pose, "спит", 0}, {"приляг", Pose, "спит", 0}, {"дремли", Pose, "спит", 0}, {"вздремни", Pose, "спит", 0}, {"sleep", Pose, "спит", 0}, {"lie", Pose, "спит", 0}, {"nap", Pose, "спит", 0},
  {"умри", Pose, "умирает", 0}, {"умирай", Pose, "умирает", 0}, {"умереть", Pose, "умирает", 0}, {"погибни", Pose, "умирает", 0}, {"погибай", Pose, "умирает", 0}, {"сдохни", Pose, "умирает", 0}, {"упади", Pose, "умирает", 0}, {"упасть", Pose, "умирает", 0}, {"падай", Pose, "умирает", 0}, {"свались", Pose, "умирает", 0}, {"рухни", Pose, "умирает", 0}, {"обморок", Pose, "умирает", 0}, {"die", Pose, "умирает", 0}, {"=dead", Pose, "умирает", 0}, {"faint", Pose, "умирает", 0}, {"fall", Pose, "умирает", 0},
  {"ударь", Pose, "бьет", 0}, {"ударить", Pose, "бьет", 0}, {"удар", Pose, "бьет", 0}, {"бей", Pose, "бьет", 0}, {"побей", Pose, "бьет", 0}, {"врежь", Pose, "бьет", 0}, {"тресни", Pose, "бьет", 0}, {"стукни", Pose, "бьет", 0}, {"вмажь", Pose, "бьет", 0}, {"кулак", Pose, "бьет", 0}, {"боксир", Pose, "бьет", 0}, {"punch", Pose, "бьет", 0}, {"=hit", Pose, "бьет", 0},
  {"пни", Pose, "пинает", 0}, {"пинай", Pose, "пинает", 0}, {"пнуть", Pose, "пинает", 0}, {"пинок", Pose, "пинает", 0}, {"лягни", Pose, "пинает", 0}, {"kick", Pose, "пинает", 0},
  {"руби", Pose, "рубит мечом", 0}, {"рубани", Pose, "рубит мечом", 0}, {"атакуй", Pose, "рубит мечом", 0}, {"атак", Pose, "рубит мечом", 0}, {"напади", Pose, "рубит мечом", 0}, {"нападай", Pose, "рубит мечом", 0}, {"сражай", Pose, "рубит мечом", 0}, {"сразись", Pose, "рубит мечом", 0}, {"дерись", Pose, "рубит мечом", 0}, {"бейся", Pose, "рубит мечом", 0}, {"мечом", Pose, "рубит мечом", 0}, {"укуси", Pose, "кусает", 0}, {"кусай", Pose, "кусает", 0}, {"клюй", Pose, "клюет", 0}, {"ужаль", Pose, "жалит", 0}, {"attack", Pose, "рубит мечом", 0}, {"slash", Pose, "рубит мечом", 0}, {"fight", Pose, "рубит мечом", 0}, {"bite", Pose, "кусает", 0},
  {"защищай", Pose, "блок", 0}, {"защитись", Pose, "блок", 0}, {"блок", Pose, "блок", 0}, {"закройся", Pose, "блок", 0}, {"прикройся", Pose, "блок", 0}, {"block", Pose, "блок", 0}, {"defend", Pose, "блок", 0}, {"guard", Pose, "блок", 0},
  {"брось", Pose, "бросает", 0}, {"бросай", Pose, "бросает", 0}, {"бросить", Pose, "бросает", 0}, {"кинь", Pose, "бросает", 0}, {"кидай", Pose, "бросает", 0}, {"кинуть", Pose, "бросает", 0}, {"метни", Pose, "бросает", 0}, {"швырни", Pose, "бросает", 0}, {"throw", Pose, "бросает", 0}, {"toss", Pose, "бросает", 0},
  {"колдуй", Pose, "колдует", 0}, {"колдов", Pose, "колдует", 0}, {"наколдуй", Pose, "колдует", 0}, {"заклина", Pose, "колдует", 0}, {"магию", Pose, "колдует", 0}, {"магия", Pose, "колдует", 0}, {"волшебств", Pose, "колдует", 0}, {"фаербол", Pose, "колдует", 0}, {"cast", Pose, "колдует", 0}, {"magic", Pose, "колдует", 0}, {"spell", Pose, "колдует", 0},
  {"радуйся", Pose, "радуется", 0}, {"порадуйся", Pose, "радуется", 0}, {"ликуй", Pose, "радуется", 0}, {"празднуй", Pose, "радуется", 0}, {"=ура", Pose, "радуется", 0}, {"победа", Pose, "радуется", 0}, {"восторг", Pose, "радуется", 0}, {"cheer", Pose, "радуется", 0}, {"celebrat", Pose, "радуется", 0}, {"=yay", Pose, "радуется", 0}, {"victory", Pose, "радуется", 0},
  {"вздрогни", Pose, "получает урон", 0}, {"=больно", Pose, "получает урон", 0}, {"урон", Pose, "получает урон", 0}, {"ранен", Pose, "получает урон", 0}, {"hurt", Pose, "получает урон", 0}, {"damage", Pose, "получает урон", 0},
  {"присядь", Pose, "приседает", 0}, {"присесть", Pose, "приседает", 0}, {"присед", Pose, "приседает", 0}, {"пригни", Pose, "приседает", 0}, {"пригнись", Pose, "приседает", 0}, {"спрячься", Pose, "приседает", 0}, {"прячься", Pose, "приседает", 0}, {"crouch", Pose, "приседает", 0}, {"duck", Pose, "приседает", 0}, {"squat", Pose, "приседает", 0}, {"hide", Pose, "приседает", 0},
  {"крадись", Pose, "крадется", 0}, {"крадуч", Pose, "крадется", 0}, {"красться", Pose, "крадется", 0}, {"подкрадись", Pose, "крадется", 0}, {"на цыпочках", Pose, "крадется", 0}, {"sneak", Pose, "крадется", 0}, {"tiptoe", Pose, "крадется", 0},
  {"ползи", Pose, "ползет", 0}, {"ползти", Pose, "ползет", 0}, {"поползи", Pose, "ползет", 0}, {"ползком", Pose, "ползет", 0}, {"ползай", Pose, "ползет", 0}, {"crawl", Pose, "ползет", 0},
  {"лети", Pose, "летит", 0}, {"летай", Pose, "летит", 0}, {"лететь", Pose, "летит", 0}, {"взлети", Pose, "летит", 0}, {"полети", Pose, "летит", 0}, {"полетай", Pose, "летит", 0}, {"пари", Pose, "летит", 0}, {"fly", Pose, "летит", 0}, {"hover", Pose, "летит", 0},
  {"плыви", Pose, "плывет", 0}, {"плавай", Pose, "плывет", 0}, {"плыть", Pose, "плывет", 0}, {"поплыви", Pose, "плывет", 0}, {"swim", Pose, "плывет", 0},
  {"лезь", Pose, "лезет", 0}, {"залезь", Pose, "лезет", 0}, {"залезай", Pose, "лезет", 0}, {"лезть", Pose, "лезет", 0}, {"карабкай", Pose, "лезет", 0}, {"вскарабк", Pose, "лезет", 0}, {"climb", Pose, "лезет", 0},
  {"кувыр", Pose, "кувырок", 0}, {"кувырок", Pose, "кувырок", 0}, {"сальто", Pose, "кувырок", 0}, {"перекат", Pose, "кувырок", 0}, {"перекатись", Pose, "кувырок", 0}, {"покатись", Pose, "кувырок", 0}, {"=roll", Pose, "кувырок", 0}, {"flip", Pose, "кувырок", 0}, {"somersault", Pose, "кувырок", 0},
  {"кружись", Pose, "кружится", 0}, {"покружись", Pose, "кружится", 0}, {"закружись", Pose, "кружится", 0}, {"крутись", Pose, "кружится", 0}, {"покрутись", Pose, "кружится", 0}, {"крутанись", Pose, "кружится", 0}, {"повертись", Pose, "кружится", 0}, {"вертись", Pose, "кружится", 0}, {"вращай", Pose, "кружится", 0}, {"юла", Pose, "кружится", 0}, {"spin", Pose, "кружится", 0}, {"twirl", Pose, "кружится", 0},
  {"толкай", Pose, "толкает", 0}, {"толкни", Pose, "толкает", 0}, {"толкать", Pose, "толкает", 0}, {"push", Pose, "толкает", 0},
  // ---- жесты
  {"поклон", Gesture, "поклон", 0}, {"поклонись", Gesture, "поклон", 0}, {"кланяй", Gesture, "поклон", 0}, {"откланяй", Gesture, "поклон", 0}, {"нагнись", Gesture, "поклон", 0}, {"наклонись", Gesture, "поклон", 0}, {"склонись", Gesture, "поклон", 0}, {"bow", Gesture, "поклон", 0},
  {"кивни", Gesture, "кивок", 0}, {"кивай", Gesture, "кивок", 0}, {"кивок", Gesture, "кивок", 0}, {"кивнуть", Gesture, "кивок", 0}, {"=да", Gesture, "кивок", 0}, {"согласись", Gesture, "кивок", 0}, {"согласен", Gesture, "кивок", 0}, {"nod", Gesture, "кивок", 0}, {"=yes", Gesture, "кивок", 0}, {"agree", Gesture, "кивок", 0},
  {"=нет", Gesture, "нет", 0}, {"помотай голов", Gesture, "нет", 0}, {"покачай голов", Gesture, "нет", 0}, {"мотай голов", Gesture, "нет", 0}, {"откажись", Gesture, "нет", 0}, {"откажи", Gesture, "нет", 0}, {"=не =согласен", Gesture, "нет", 0}, {"=no", Gesture, "нет", 0}, {"shake head", Gesture, "нет", 0}, {"refuse", Gesture, "нет", 0},
  {"пожми плеч", Gesture, "пожать плечами", 0}, {"пожать плеч", Gesture, "пожать плечами", 0}, {"плечами", Gesture, "пожать плечами", 0}, {"=не =знаю", Gesture, "пожать плечами", 0}, {"=незнаю", Gesture, "пожать плечами", 0}, {"shrug", Gesture, "пожать плечами", 0},
  {"хлопай", Gesture, "хлопки", 0}, {"похлопай", Gesture, "хлопки", 0}, {"захлопай", Gesture, "хлопки", 0}, {"хлопни", Gesture, "хлопки", 0}, {"хлопать", Gesture, "хлопки", 0}, {"аплод", Gesture, "хлопки", 0}, {"поаплод", Gesture, "хлопки", 0}, {"=браво", Gesture, "хлопки", 0}, {"clap", Gesture, "хлопки", 0}, {"applau", Gesture, "хлопки", 0},
  {"салют", Gesture, "салют", 0}, {"отдай честь", Gesture, "салют", 0}, {"честь", Gesture, "салют", 0}, {"козырни", Gesture, "салют", 0}, {"salute", Gesture, "салют", 0},
  {"покажи", Gesture, "показать", 0}, {"укажи", Gesture, "показать", 0}, {"указывай", Gesture, "показать", 0}, {"тыкни пальцем", Gesture, "показать", 0}, {"point", Gesture, "показать", 0},
  {"думай", Gesture, "думать", 0}, {"подумай", Gesture, "думать", 0}, {"задумайся", Gesture, "думать", 0}, {"поразмысли", Gesture, "думать", 0}, {"размышляй", Gesture, "думать", 0}, {"почеши", Gesture, "думать", 0}, {"think", Gesture, "думать", 0}, {"wonder", Gesture, "думать", 0},
  {"потянись", Gesture, "потянуться", 0}, {"потягивай", Gesture, "потянуться", 0}, {"потянуться", Gesture, "потянуться", 0}, {"разомнись", Gesture, "потянуться", 0}, {"разминка", Gesture, "потянуться", 0}, {"зарядк", Gesture, "приседания", 0}, {"stretch", Gesture, "потянуться", 0},
  {"испугайся", Gesture, "испуг", 0}, {"пугайся", Gesture, "испуг", 0}, {"бойся", Gesture, "испуг", 0}, {"испуг", Gesture, "испуг", 0}, {"страх", Gesture, "испуг", 0}, {"ужас", Gesture, "испуг", 0}, {"scared", Gesture, "испуг", 0}, {"fear", Gesture, "испуг", 0},
  {"руки вверх", Gesture, "руки вверх", 0}, {"подними руки", Gesture, "руки вверх", 0}, {"подними лап", Gesture, "руки вверх", 0}, {"сдавайся", Gesture, "руки вверх", 0}, {"сдайся", Gesture, "руки вверх", 0}, {"hands up", Gesture, "руки вверх", 0}, {"surrender", Gesture, "руки вверх", 0},
  {"подними руку", Gesture, "правая рука вверх", 0}, {"подними прав", Gesture, "правая рука вверх", 0}, {"рука вверх", Gesture, "правая рука вверх", 0}, {"raise hand", Gesture, "правая рука вверх", 0}, {"raise your hand", Gesture, "правая рука вверх", 0},
  {"подними лев", Gesture, "левая рука вверх", 0}, {"подними ног", Gesture, "нога вверх", 0},
  {"вытяни рук", Gesture, "руки вперед", 0}, {"руки вперед", Gesture, "руки вперед", 0},
  {"смейся", Gesture, "смех", 0}, {"засмейся", Gesture, "смех", 0}, {"посмейся", Gesture, "смех", 0}, {"смеяться", Gesture, "смех", 0}, {"хохочи", Gesture, "смех", 0}, {"хахах", Gesture, "смех", 0}, {"=хаха", Gesture, "смех", 0}, {"laugh", Gesture, "смех", 0},
  {"плач", Gesture, "плач", 0}, {"заплачь", Gesture, "плач", 0}, {"поплачь", Gesture, "плач", 0}, {"плакать", Gesture, "плач", 0}, {"рыдай", Gesture, "плач", 0}, {"cry", Gesture, "плач", 0}, {"=sob", Gesture, "плач", 0},
  {"обними", Gesture, "обнять", 0}, {"обнять", Gesture, "обнять", 0}, {"обнимай", Gesture, "обнять", 0}, {"объят", Gesture, "обнять", 0}, {"обнимаш", Gesture, "обнять", 0}, {"hug", Gesture, "обнять", 0},
  {"оглядись", Gesture, "оглядеться", 0}, {"оглядывайся", Gesture, "оглядеться", 0}, {"осмотрись", Gesture, "оглядеться", 0}, {"осматривайся", Gesture, "оглядеться", 0}, {"посмотри вокруг", Gesture, "оглядеться", 0}, {"по сторонам", Gesture, "оглядеться", 0}, {"ищи", Gesture, "оглядеться", 0}, {"поищи", Gesture, "оглядеться", 0}, {"look around", Gesture, "оглядеться", 0}, {"search", Gesture, "оглядеться", 0},
  {"зевни", Gesture, "зевок", 0}, {"зевай", Gesture, "зевок", 0}, {"зевок", Gesture, "зевок", 0}, {"yawn", Gesture, "зевок", 0},
  {"приседай", Gesture, "приседания", 0}, {"поприседай", Gesture, "приседания", 0}, {"приседания", Gesture, "приседания", 0}, {"squats", Gesture, "приседания", 0},
  {"отжимай", Gesture, "отжимания", 0}, {"отожмись", Gesture, "отжимания", 0}, {"отжимания", Gesture, "отжимания", 0}, {"поотжимайся", Gesture, "отжимания", 0}, {"pushup", Gesture, "отжимания", 0}, {"push up", Gesture, "отжимания", 0},
  {"виляй", Gesture, "виляние", 0}, {"повиляй", Gesture, "виляние", 0}, {"вильни", Gesture, "виляние", 0}, {"хвост", Gesture, "виляние", 0}, {"wag", Gesture, "виляние", 0},
  {"гавкни", Gesture, "лай", 0}, {"гавкай", Gesture, "лай", 0}, {"гавк", Gesture, "лай", 0}, {"лай", Gesture, "лай", 0}, {"=голос", Gesture, "лай", 0}, {"рычи", Gesture, "лай", 0}, {"зарычи", Gesture, "лай", 0}, {"мяукни", Gesture, "лай", 0}, {"мяукай", Gesture, "лай", 0}, {"крикни", Gesture, "лай", 0}, {"кричи", Gesture, "лай", 0}, {"bark", Gesture, "лай", 0}, {"growl", Gesture, "лай", 0}, {"roar", Gesture, "лай", 0}, {"shout", Gesture, "лай", 0},
  {"стреля", Gesture, "выстрел", 0}, {"стрельни", Gesture, "выстрел", 0}, {"выстрели", Gesture, "выстрел", 0}, {"пали из", Gesture, "выстрел", 0}, {"огонь", Gesture, "выстрел", 0}, {"shoot", Gesture, "выстрел", 0}, {"=fire", Gesture, "выстрел", 0},
  {"поцелуй", Gesture, "поцелуй", 0}, {"чмок", Gesture, "поцелуй", 0}, {"kiss", Gesture, "поцелуй", 0},
  {"к бою", Gesture, "боевая стойка", 0}, {"боевую", Gesture, "боевая стойка", 0}, {"боевая", Gesture, "боевая стойка", 0}, {"стойку", Gesture, "боевая стойка", 0}, {"стойка", Gesture, "боевая стойка", 0}, {"приготовься", Gesture, "боевая стойка", 0}, {"ready", Gesture, "боевая стойка", 0},
};

// слова, которые ничего не меняют
const char* FILLER[] = {"а", "но", "ну", "же", "ка", "пожалуйста", "плиз", "давай", "давайте", "теперь", "еще", "немного", "немножко", "сначала", "стань", "станьте", "ты", "вы", "мне", "меня", "себя", "свой", "свою", "свои",
  "это", "этот", "эту", "эти", "там", "тут", "сделай", "сделать", "сделаешь", "выполни", "изобрази", "можешь", "можно", "хочу", "чтобы", "чтоб", "он", "она", "они", "его", "ее", "их", "персонаж", "герой",
  "рукой", "руками", "руку", "руки", "головой", "телом", "просто", "быть", "будь", "надо", "нужно", "что", "по", "у", "из", "под", "над", "при", "все", "всем", "тоже", "опять", "снова", "чуть",
  "вон", "вот", "тот", "та", "то", "те", "какой", "нибудь", "голову", "down", "up", "the", "a", "an", "please", "your", "you", "now", "it", "him", "her", "them", "do", "make", "and", "of", "with", "some", "bit", "just", "can", "could", "hand", "hands"};
const char* ME[] = {"мне", "меня", "мной", "мною", "нам", "нас", "игроку", "игрока", "игроком", "камере", "камеру", "камерой", "me", "us", "player", "camera"};
const std::pair<const char*, int> NUMS[] = {{"один", 1}, {"одну", 1}, {"одна", 1}, {"два", 2}, {"две", 2}, {"пару", 2}, {"пара", 2}, {"три", 3}, {"четыре", 4}, {"пять", 5}, {"шесть", 6}, {"семь", 7}, {"восемь", 8}, {"девять", 9}, {"десять", 10},
  {"пятнадцать", 15}, {"двадцать", 20}, {"тридцать", 30}, {"сорок", 40}, {"пятьдесят", 50}, {"сто", 100}, {"несколько", 3}, {"много", 5}, {"one", 1}, {"two", 2}, {"three", 3}, {"four", 4}, {"five", 5}, {"six", 6}, {"seven", 7}, {"eight", 8}, {"nine", 9}, {"ten", 10}};

struct Pat { std::vector<U> words; std::vector<char> exact; size_t len; const W* w; };
const std::vector<Pat>& patterns() {
  static const std::vector<Pat> all = [] {
    std::vector<Pat> r;
    for (const W& w : WORDS) {
      Pat p; p.w = &w; p.len = 0; U s = decode(w.pat), cur; s += U' '; bool ex = false;
      for (char32_t c : s) { if (c == ' ') { p.words.push_back(cur); p.exact.push_back(ex); p.len += cur.size(); cur.clear(); ex = false; } else if (c == '=') ex = true; else cur += c; }
      r.push_back(p);
    }
    return r;
  }();
  return all;
}
bool starts(const U& w, const U& p) { return w.size() >= p.size() && w.compare(0, p.size(), p) == 0; }
int editDistance(const U& a, const U& b) {
  std::vector<int> d(b.size() + 1); for (size_t j = 0; j <= b.size(); j++) d[j] = (int)j;
  for (size_t i = 1; i <= a.size(); i++) { int prev = d[0]; d[0] = (int)i; for (size_t j = 1; j <= b.size(); j++) { int t = d[j]; d[j] = std::min({d[j] + 1, d[j - 1] + 1, prev + (a[i - 1] != b[j - 1])}); prev = t; } }
  return d[b.size()];
}
// лучшая запись словаря, начинающаяся с этого слова: сначала самая длинная по числу слов, потом по буквам
const Pat* match(const std::vector<U>& t, size_t i) {
  const Pat* best = nullptr;
  for (const Pat& p : patterns()) {
    if (i + p.words.size() > t.size()) continue;
    bool ok = true; for (size_t k = 0; k < p.words.size() && ok; k++) ok = p.exact[k] ? t[i + k] == p.words[k] : starts(t[i + k], p.words[k]);
    if (ok && (!best || p.words.size() > best->words.size() || (p.words.size() == best->words.size() && p.len > best->len))) best = &p;
  }
  return best;
}
const Pat* fuzzy(const U& w) {   // опечатка: «перепрегни», «танцуй»
  if (w.size() < 5) return nullptr;
  const Pat* best = nullptr; size_t bestLen = 0;
  for (const Pat& p : patterns()) {
    if (p.words.size() != 1 || p.exact[0]) continue; const U& s = p.words[0]; if (s.size() < 5 || s.size() > w.size() + 1) continue;
    int d = 9; for (size_t n = s.size() - 1; n <= s.size() + 1 && n <= w.size(); n++) d = std::min(d, editDistance(w.substr(0, n), s));
    if (d <= 1 && s[0] == w[0] && s.size() > bestLen) best = &p, bestLen = s.size();
  }
  return best;
}
bool any(const U& w, std::initializer_list<const char*> l) { for (const char* s : l) if (starts(w, decode(s))) return true; return false; }
bool is(const U& w, std::initializer_list<const char*> l) { for (const char* s : l) if (w == decode(s)) return true; return false; }
bool moving(Type t) { return t == Move || t == Goto || t == Follow || t == Away || t == Around || t == Wander; }
bool armPose(const std::string& p) { return p == "машет рукой" || p == "бьет" || p == "блок" || p == "бросает" || p == "колдует" || p == "радуется" || p == "рубит мечом"; }
bool walkPose(const std::string& p) { for (const char* w : {"крадется", "ползет", "летит", "плывет", "идет"}) if (p.rfind(w, 0) == 0) return true; return false; }
bool footGesture(const std::string& p) { return p == "приседания" || p == "отжимания" || p == "нога вверх"; }
}

std::string stem(const std::string& word) {
  U s = decode(word), o; for (char32_t c : s) if (letter(c) && !(c >= '0' && c <= '9')) o += c;
  static const char* END[] = {"иями", "ями", "ами", "ией", "ого", "его", "ому", "ему", "ыми", "ими", "ой", "ей", "ом", "ем", "ам", "ям", "ах", "ях", "ов", "ев", "ый", "ий", "ая", "яя", "ое", "ее", "ую", "юю", "ия", "а", "я", "о", "е", "ы", "и", "у", "ю", "ь", "й"};
  for (const char* e : END) { U u = decode(e); if (o.size() >= u.size() + 3 && o.compare(o.size() - u.size(), u.size(), u) == 0) { o.resize(o.size() - u.size()); break; } }
  if (!o.empty() && o.back() == U'ь' && o.size() > 3) o.pop_back();
  return encode(o);
}

Result parse(const std::string& text, const std::vector<std::string>& custom) {
  Result R; std::vector<U> t = split(decode(text));
  // свои названия
  struct Own { std::vector<U> words; const std::string* name; };
  std::vector<Own> own;
  for (const std::string& n : custom) { Own o; o.name = &n; for (const U& w : split(decode(n))) if (w != U",") o.words.push_back(w); if (!o.words.empty()) own.push_back(o); }

  Cmd cur; bool has = false, neg = false, negated = false, sync = false, weak = false;
  std::string style, prep; int num = -1; float speed = 1, power = 1; char dir = 0; bool inPlaceWord = false, runWord = false, stopped = false; float seconds = 0; int times = 0;
  auto finish = [&] {
    if (!has) return;
    if (cur.type == Pose && walkPose(cur.phrase)) { cur.type = Move; cur.overlay = cur.phrase; cur.overlayPose = true; cur.phrase.clear(); cur.speed *= .6f; }
    if (moving(cur.type) && cur.overlay.empty() && !style.empty() && style != " быстро" && style != " медленно") { cur.overlay = (cur.run ? "бежит" : "идет") + style; cur.overlayPose = true; }
    else if (cur.overlayPose && walkPose(cur.overlay)) cur.overlay += style;
    if (cur.type == Pose) { std::string s = cur.phrase + style; if (cur.repeat > 1) s += " " + std::to_string(cur.repeat) + " раза"; if (cur.seconds > 0) s += " " + std::to_string((int)cur.seconds) + " секунд"; cur.phrase = s; }
    if (cur.type == Jump && cur.dir && cur.jump != JumpOver && cur.jump != JumpOnto) {
      if (cur.dir == 'F') cur.jump = JumpForward; else if (cur.dir == 'B') cur.jump = JumpBack; else cur.jump = JumpSide;
    }
    if (cur.type == Turn && cur.angle == 0) { if (cur.dir == 'L' || cur.dir == 'R') cur.angle = 90; else if (cur.dir == 'B') cur.angle = 180; else if (cur.target.empty()) cur.target = "@me"; }
    R.list.push_back(cur); has = false;
  };
  auto begin = [&](Cmd c) {
    finish(); cur = std::move(c); has = true;
    cur.speed *= speed; cur.power *= power; if (dir) cur.dir = dir; if (runWord) cur.run = true;
    if (times) cur.repeat = times; if (seconds > 0) cur.seconds = seconds; if (inPlaceWord && cur.type == Jump) cur.jump = JumpUp;
    speed = power = 1; dir = 0; times = 0; seconds = 0; inPlaceWord = runWord = false;
  };
  auto clause = [&] { finish(); style.clear(); prep.clear(); neg = sync = weak = false; num = -1; speed = power = 1; dir = 0; times = 0; seconds = 0; inPlaceWord = runWord = false; };
  auto setTarget = [&](const std::string& w) {
    if (!has) { Cmd c; c.type = prep == "за" ? Follow : prep == "от" ? Away : prep == "вокруг" ? Around : prep == "через" ? Jump : Goto; if (c.type == Jump) c.jump = JumpOver; begin(c); }
    if (prep == "на" && (cur.type == StandUp || (cur.type == Pose && cur.phrase == "лезет"))) { cur.type = Jump; cur.jump = JumpOnto; cur.phrase.clear(); }
    if (prep == "к") { if (cur.type == Turn || cur.type == Look || cur.type == Gesture) { if (cur.type != Gesture) cur.type = Look; } else if (cur.type == Move || cur.type == Wander) cur.type = Goto; }
    else if (prep == "за") { if (cur.type == Move || cur.type == Goto) cur.type = Follow; }
    else if (prep == "от") { if (cur.type == Move || cur.type == Goto) cur.type = Away; }
    else if (prep == "вокруг") { if (moving(cur.type)) cur.type = Around; }
    else if (prep == "через") { if (moving(cur.type)) cur.type = Jump, cur.jump = JumpOver; else if (cur.type == Jump) cur.jump = JumpOver; }
    else if (prep == "на") { if (cur.type == Jump && cur.jump == JumpAuto) cur.jump = JumpOnto; else if (cur.type == Turn) cur.type = Look; }
    else if (prep == "до") { if (cur.type == Move) cur.type = Goto; }
    cur.target = w; prep.clear();
  };

  for (size_t i = 0; i < t.size(); i++) {
    const U& w = t[i];
    // свои названия важнее всего
    { const Own* best = nullptr;
      for (const Own& o : own) {
        if (i + o.words.size() > t.size()) continue; bool ok = true;
        for (size_t k = 0; k < o.words.size() && ok; k++) { const U& a = o.words[k]; ok = t[i + k] == a || (a.size() > 4 && starts(t[i + k], a.substr(0, a.size() - 2))); }
        if (ok && (!best || o.words.size() > best->words.size())) best = &o;
      }
      if (best) { Cmd c; c.type = Gesture; c.phrase = *best->name; if (neg) neg = false; else begin(c); i += best->words.size() - 1; sync = weak = false; continue; }
    }
    if (is(w, {"дальше"}) && has && cur.type == Jump) { cur.power *= 1.5f; continue; }
    if (is(w, {"через"})) {   // «через 2 секунды», «через минуту» — пауза, а не прыжок
      size_t k = i + 1; int n = 1;
      if (k < t.size() && t[k][0] >= '0' && t[k][0] <= '9') { n = 0; for (char32_t c : t[k]) if (c >= '0' && c <= '9' && n < 600) n = n * 10 + int(c - '0'); k++; }
      else if (k < t.size() && is(t[k], {"пару"})) n = 2, k++;
      else if (k < t.size()) for (auto& m : NUMS) if (t[k] == decode(m.first)) { n = m.second; k++; break; }
      bool sec = k < t.size() && (any(t[k], {"секунд"}) || is(t[k], {"сек"})), mins = k < t.size() && any(t[k], {"минут"});
      if (sec || mins) { clause(); stopped = false; Cmd c; c.type = Wait; c.seconds = (float)std::clamp(n * (mins ? 60 : 1), 1, 600); begin(c); finish(); i = k; continue; }
    }
    if (is(w, {",", "потом", "затем", "then", "после", "дальше", "далее", "следом", "next", "after"})) { clause(); stopped = false; continue; }
    if (is(w, {"и", "and"})) { sync = true; continue; }
    if (is(w, {"одновременно", "пока", "while"})) { sync = true; continue; }

    // числа и единицы
    int value = -1;
    if (w[0] >= '0' && w[0] <= '9') { value = 0; for (char32_t c : w) if (c >= '0' && c <= '9' && value < 100000) value = value * 10 + int(c - '0'); }
    else for (auto& n : NUMS) if (w == decode(n.first)) { value = n.second; break; }
    if (value >= 0) { num = value; if (prep == "на") prep.clear(); continue; }
    if (is(w, {"дважды", "twice"})) { if (has) cur.repeat = 2; else times = 2; continue; }
    if (is(w, {"трижды", "thrice"})) { if (has) cur.repeat = 3; else times = 3; continue; }
    if (is(w, {"раз", "раза", "разок", "times", "time"})) { int k = std::clamp(num < 0 ? 1 : num, 1, 50); if (has) cur.repeat = k; else times = k; num = -1; continue; }
    if (any(w, {"секунд", "second"}) || is(w, {"сек", "s"}) || (num >= 0 && is(w, {"с"}))) { float s = (float)std::clamp(num < 0 ? 1 : num, 1, 600); if (has) cur.seconds = s; else seconds = s; num = -1; continue; }
    if (any(w, {"градус", "degree"})) { if (has && num >= 0) cur.angle = (float)num; num = -1; continue; }
    bool meters = any(w, {"метр", "meter", "metre"}) || is(w, {"м", "m"}), steps = num >= 0 && (is(w, {"шаг", "шага", "шагов", "step", "steps"}));
    if (meters || steps) {
      float d = std::min(num < 0 ? 1.f : (float)num, 200.f) * (steps ? .7f : 1.f); num = -1;
      if (!has || !(moving(cur.type) || cur.type == Jump)) { Cmd c; c.type = Move; begin(c); }
      cur.dist = d; continue;
    }
    if (is(w, {"шаг", "step"}) && !(has && moving(cur.type))) { Cmd c; c.type = Move; c.dist = .7f; if (!neg) begin(c); neg = false; continue; }

    // направления и уточнения
    char head = is(w, {"назад", "back", "backward", "backwards"}) ? 'B' : any(w, {"вперед", "forward"}) || is(w, {"прямо", "ahead"}) ? 'F' : any(w, {"влево", "налево", "левее", "left"}) ? 'L' : any(w, {"вправо", "направо", "правее", "right"}) ? 'R' : 0;
    if (head) {
      if (has && cur.type == Pose && walkPose(cur.phrase)) { cur.type = Move; cur.overlay = cur.phrase; cur.overlayPose = true; cur.phrase.clear(); cur.speed *= .6f; cur.dir = head; }
      else if (has && (moving(cur.type) || cur.type == Jump || cur.type == Turn || cur.type == Look) && !cur.dir) cur.dir = head;
      else if (has && (cur.type == Pose || cur.type == Gesture)) continue;   // «сальто назад» — на месте
      else { bool verbNext = false; for (size_t k = i + 1; k < t.size() && t[k] != U","; k++) if (const Pat* p = match(t, k)) { verbNext = moving(p->w->type) || p->w->type == Jump || p->w->type == Turn; break; }
        if (verbNext) dir = head; else { Cmd c; c.type = Move; c.dir = head; begin(c); } }
      continue;
    }
    if (is(w, {"бегом", "бегая"})) { if (has && moving(cur.type)) cur.run = true; else if (!has) runWord = true; else runWord = true; if (!has) { bool verb = false; for (size_t k = i + 1; k < t.size() && t[k] != U","; k++) if (match(t, k)) { verb = true; break; } if (!verb) { Cmd c; c.type = Move; c.run = true; begin(c); } } continue; }
    if (any(w, {"быстр", "стремит", "резко", "скорее", "поскорее", "fast", "quick", "speed"})) { if (has) { cur.speed *= 1.45f; if (cur.type == Move || cur.type == Goto) cur.run = true; } else speed *= 1.45f, runWord = true; style += " быстро"; continue; }
    if (any(w, {"медлен", "тихо", "тихонько", "осторож", "slow", "careful", "quiet"})) { if (has) cur.speed *= .6f; else speed *= .6f; style += " медленно"; continue; }
    if (any(w, {"высок", "выше", "повыше", "сильн", "посильнее", "мощн", "high", "strong", "hard"})) { if (has) cur.power *= 1.4f; else power *= 1.4f; style += " сильно"; continue; }
    if (any(w, {"далек", "дальше", "подальше", "длинн", "far", "long"})) { if (has) cur.power *= 1.5f; else power *= 1.5f; continue; }
    if (any(w, {"слегка", "легонько", "слабо", "weak", "gently"})) { if (has) cur.power *= .7f; else power *= .7f; style += " слегка"; continue; }
    if (any(w, {"груст", "печал", "уныл", "sad"})) { style += " грустно"; continue; }
    if (any(w, {"устал", "измуч", "tired"})) { style += " устало"; continue; }
    if (any(w, {"весел", "радостн", "счастлив", "happ", "joy"})) { style += " весело"; continue; }
    if (any(w, {"пьян", "шата", "drunk"})) { style += " пьяный"; continue; }
    if (any(w, {"хрома", "прихрам", "limp"})) { style += " хромая"; if (!has) { Cmd c; c.type = Pose; c.phrase = "идет"; begin(c); } continue; }
    if (is(w, {"месте"}) && prep == "на") { prep.clear(); if (has && cur.type == Jump) cur.jump = JumpUp; else if (has && moving(cur.type)) { Cmd c; c.type = Pose; c.phrase = cur.run ? "бежит" : "идет"; has = false; begin(c); } else inPlaceWord = true; continue; }
    if (is(w, {"ногой", "ногу", "ногами"}) && has && cur.type == Pose && cur.phrase == "бьет") { cur.phrase = "пинает"; continue; }
    if (is(w, {"мечом", "саблей", "топором"}) && has && cur.type == Pose && cur.phrase == "бьет") { cur.phrase = "рубит мечом"; continue; }
    if (any(w, {"крыл", "wing"}) && has && cur.type == Pose && cur.phrase == "машет рукой") { cur.phrase = "летит"; continue; }

    // предлоги
    if (is(w, {"не", "dont", "not"}) && !(match(t, i) && match(t, i)->words.size() > 1)) { neg = true; continue; }
    if (is(w, {"к", "ко", "to", "toward", "towards"})) { const Pat* p = match(t, i); if (!(p && p->words.size() > 1)) { prep = "к"; continue; } }
    if (is(w, {"за", "behind", "after"}) && !(match(t, i) && match(t, i)->words.size() > 1)) { prep = "за"; continue; }
    if (is(w, {"от", "from"})) { prep = "от"; continue; }
    if (is(w, {"через", "over"})) { prep = "через"; continue; }
    if (is(w, {"вокруг", "around"}) && has) { prep = "вокруг"; if (moving(cur.type)) cur.type = Around; continue; }
    if (is(w, {"на", "в", "во", "on", "onto", "at"})) { const Pat* p = match(t, i); if (!(p && p->words.size() > 1)) { prep = "на"; continue; } }
    if (is(w, {"до", "till", "until"})) { prep = "до"; continue; }
    if (is(w, {"с", "со"})) { prep = "с"; continue; }
    // «ко мне», «за игроком», «на меня»
    bool me = false; for (const char* m : ME) if (w == decode(m)) me = true;
    if (me && (!prep.empty() || (has && (cur.type == Goto || cur.type == Follow || cur.type == Look || cur.type == Turn || cur.type == Around || cur.type == Jump)))) { setTarget("@me"); continue; }

    if (is(w, {"его", "ее", "их", "него", "нее", "них", "it", "him", "her", "them"}) && has && cur.target.empty() && !R.list.empty() && !R.list.back().target.empty() && (cur.type == Jump || cur.type == Around || cur.type == Look || cur.type == Goto)) { cur.target = R.list.back().target; prep.clear(); continue; }
    auto filler = [&](const U& x) { for (const char* f : FILLER) if (x == decode(f)) return true; return false; };
    // после предлога идёт имя цели, даже если похоже на глагол («к машине»)
    bool noun = any(w, {"машин", "блок"}) && has && cur.target.empty() && !sync && (cur.type == Jump || cur.type == Goto || cur.type == Around || cur.type == Look);
    if (noun || (!prep.empty() && prep != "с" && !filler(w) && !any(w, {"боев", "стойк", "цыпоч", "бою"}))) {
      std::string name = encode(w);   // прилагательное и существительное вместе: «к красной двери»
      if (i + 1 < t.size() && t[i + 1] != U"," && w.size() > 4) {
        static const char* ADJ[] = {"ой", "ый", "ий", "ая", "яя", "ую", "юю", "ому", "ему", "ого", "его", "ые", "ие", "ей"};
        for (const char* e : ADJ) { U u = decode(e); if (w.compare(w.size() - u.size(), u.size(), u) == 0 && !is(t[i + 1], {"и", "потом", "затем"}) && (!match(t, i + 1) || any(t[i + 1], {"машин", "блок"}))) { name += " " + encode(t[++i]); break; } }
      }
      if (noun && prep.empty()) cur.target = name; else setTarget(name);
      continue;
    }
    const Pat* p = match(t, i);
    if (!p) { bool fill = false; for (const char* f : FILLER) if (w == decode(f)) fill = true; if (fill) continue; }
    bool wantsTarget = has && cur.target.empty() && (cur.type == Jump || cur.type == Goto || cur.type == Follow || cur.type == Around || cur.type == Look || cur.type == Away);
    if (!p && prep.empty() && !wantsTarget) p = fuzzy(w);
    if (p) {
      i += p->words.size() - 1;
      if (neg) { neg = false; negated = true; continue; }
      if (stopped) continue;   // «хватит танцевать» — только остановиться
      const W& e = *p->w; Cmd c; c.type = e.type;
      std::string arg = e.arg;
      if (e.type == Pose || e.type == Gesture) c.phrase = arg;
      else if (arg == "run") c.run = true; else if (arg == "step") c.dist = .7f; else c.target = arg;
      if (e.type == Jump) c.jump = (JumpMode)e.x; else if (e.type == Turn) c.angle = (float)e.x;
      if (num >= 0 && e.type != Move) { c.repeat = std::clamp(num, 1, 50); num = -1; }
      // «покажи танец» — не жест «показать», а сам танец
      if (has && weak) { has = false; }
      weak = e.type == Gesture && arg == "показать";
      if (has) {
        bool gesture = (c.type == Gesture && !footGesture(c.phrase)) || (c.type == Pose && armPose(c.phrase));
        if (sync && gesture && moving(cur.type)) { cur.overlay = c.phrase; cur.overlayPose = c.type == Pose; sync = false; continue; }
        if (sync && moving(c.type) && (cur.type == Gesture || (cur.type == Pose && armPose(cur.phrase)))) { c.overlay = cur.phrase; c.overlayPose = cur.type == Pose; has = false; begin(c); sync = false; continue; }
        // одно и то же дважды подряд («иди шагай», «бей кулаком», «беги быстро») — одна команда
        bool same = c.type == cur.type && (c.type != Pose && c.type != Gesture ? true : c.phrase == cur.phrase);
        if (same && !sync) { cur.run |= c.run; if (c.type == Jump && cur.jump == JumpAuto) cur.jump = c.jump; if (cur.target.empty()) cur.target = c.target; if (cur.angle == 0) cur.angle = c.angle; continue; }
        // «повернись ко мне» — только повернуться
        if (c.type == Goto && !c.target.empty() && (cur.type == Turn || cur.type == Look) && !sync) { cur.type = Look; cur.target = c.target; continue; }
        // «сядь и помаши» — одной фразой для AutoAnim
        if (sync && c.type == Pose && armPose(c.phrase) && cur.type == Pose && !armPose(cur.phrase)) { cur.phrase += " и " + c.phrase; sync = false; continue; }
        if (c.type == Move && (cur.type == Goto || cur.type == Follow || cur.type == Away || cur.type == Around) && !sync) { cur.run |= c.run; continue; }
        if (moving(c.type) && c.type != Move && cur.type == Move && cur.dist == 0 && !sync) { c.run |= cur.run; c.dir = cur.dir; has = false; }
        if (c.type == Pose && walkPose(c.phrase) && moving(cur.type)) { cur.speed *= .6f; cur.overlay = c.phrase; cur.overlayPose = true; continue; }
        if (moving(c.type) && cur.type == Pose && walkPose(cur.phrase)) { c.overlay = cur.phrase; c.overlayPose = true; c.speed *= .6f; has = false; begin(c); continue; }
      }
      sync = false; if (c.type == Stop) stopped = true; begin(c);
      if (!prep.empty() && !c.target.empty()) prep.clear();
      continue;
    }
    // незнакомое слово: это цель («перепрыгни забор», «подойди к двери») или правда незнакомое
    if (has && cur.target.empty() && (cur.type == Jump || cur.type == Goto || cur.type == Follow || cur.type == Around || cur.type == Look)) { cur.target = encode(w); continue; }
    if (has && cur.type == Away && cur.target.empty()) { cur.target = encode(w); continue; }
    R.unknown.push_back(encode(w)); prep.clear();
  }
  // «ещё раз», одинокие числа, направления
  if (!has && (dir || times || seconds > 0) && R.list.empty() && dir) { Cmd c; c.type = Move; begin(c); }
  finish();
  if (R.list.empty() && negated) { Cmd c; c.type = Stop; R.list.push_back(c); }
  return R;
}
}
