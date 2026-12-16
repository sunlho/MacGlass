#include "platform/PinyinSearch.h"

#include <QChar>
#include <QHash>
#include <QMutex>
#include <QRegularExpression>
#include <array>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace macglass {

namespace {

const QHash<QChar, QString>& fullPinyinMap()
{
    static const QHash<QChar, QString> kMap = {
        {QChar(0x5FAE), QStringLiteral("wei")},   // 微
        {QChar(0x4FE1), QStringLiteral("xin")},   // 信
        {QChar(0x6296), QStringLiteral("dou")},   // 抖
        {QChar(0x97F3), QStringLiteral("yin")},   // 音
        {QChar(0x817E), QStringLiteral("teng")},  // 腾
        {QChar(0x8BAF), QStringLiteral("xun")},   // 讯
        {QChar(0x98DE), QStringLiteral("fei")},   // 飞
        {QChar(0x4E66), QStringLiteral("shu")},   // 书
        {QChar(0x9489), QStringLiteral("ding")},  // 钉
        {QChar(0x7F51), QStringLiteral("wang")},  // 网
        {QChar(0x6613), QStringLiteral("yi")},    // 易
        {QChar(0x4E91), QStringLiteral("yun")},   // 云
        {QChar(0x4E50), QStringLiteral("le")},    // 乐
        {QChar(0x9177), QStringLiteral("ku")},    // 酷
        {QChar(0x72D7), QStringLiteral("gou")},   // 狗
        {QChar(0x6211), QStringLiteral("wo")},    // 我
        {QChar(0x6C7D), QStringLiteral("qi")},    // 汽
        {QChar(0x6C34), QStringLiteral("shui")},  // 水
        {QChar(0x864E), QStringLiteral("hu")},    // 虎
        {QChar(0x7259), QStringLiteral("ya")},    // 牙
        {QChar(0x6597), QStringLiteral("dou")},   // 斗
        {QChar(0x9C7C), QStringLiteral("yu")},    // 鱼
        {QChar(0x54D4), QStringLiteral("bi")},    // 哔
        {QChar(0x54E9), QStringLiteral("li")},    // 哩
        {QChar(0x7231), QStringLiteral("ai")},    // 爱
        {QChar(0x5947), QStringLiteral("qi")},    // 奇
        {QChar(0x827A), QStringLiteral("yi")},    // 艺
        {QChar(0x4F18), QStringLiteral("you")},   // 优
        {QChar(0x8292), QStringLiteral("mang")},  // 芒
        {QChar(0x679C), QStringLiteral("guo")},   // 果
        {QChar(0x89C6), QStringLiteral("shi")},   // 视
        {QChar(0x9891), QStringLiteral("pin")},   // 频
        {QChar(0x767E), QStringLiteral("bai")},   // 百
        {QChar(0x5EA6), QStringLiteral("du")},    // 度
        {QChar(0x76D8), QStringLiteral("pan")},   // 盘
        {QChar(0x963F), QStringLiteral("a")},     // 阿
        {QChar(0x91CC), QStringLiteral("li")},    // 里
        {QChar(0x5938), QStringLiteral("kua")},   // 夸
        {QChar(0x514B), QStringLiteral("ke")},    // 克
        {QChar(0x8FC5), QStringLiteral("xun")},   // 迅
        {QChar(0x96F7), QStringLiteral("lei")},   // 雷
        {QChar(0x526A), QStringLiteral("jian")},  // 剪
        {QChar(0x6620), QStringLiteral("ying")},  // 映
        {QChar(0x7F8E), QStringLiteral("mei")},   // 美
        {QChar(0x56FE), QStringLiteral("tu")},    // 图
        {QChar(0x79C0), QStringLiteral("xiu")},   // 秀
        {QChar(0x9192), QStringLiteral("xing")},  // 醒
        {QChar(0x753B), QStringLiteral("hua")},   // 画
        {QChar(0x677F), QStringLiteral("ban")},   // 板
        {QChar(0x91D1), QStringLiteral("jin")},   // 金
        {QChar(0x5C71), QStringLiteral("shan")},  // 山
        {QChar(0x6587), QStringLiteral("wen")},   // 文
        {QChar(0x6863), QStringLiteral("dang")},  // 档
        {QChar(0x8868), QStringLiteral("biao")},  // 表
        {QChar(0x683C), QStringLiteral("ge")},    // 格
        {QChar(0x6F14), QStringLiteral("yan")},   // 演
        {QChar(0x793A), QStringLiteral("shi")},   // 示
        {QChar(0x5907), QStringLiteral("bei")},   // 备
        {QChar(0x5FD8), QStringLiteral("wang")},  // 忘
        {QChar(0x5F55), QStringLiteral("lu")},    // 录
        {QChar(0x8BA1), QStringLiteral("ji")},    // 计
        {QChar(0x7B97), QStringLiteral("suan")},  // 算
        {QChar(0x5668), QStringLiteral("qi")},    // 器
        {QChar(0x7EC8), QStringLiteral("zhong")}, // 终
        {QChar(0x7AEF), QStringLiteral("duan")},  // 端
        {QChar(0x8BBE), QStringLiteral("she")},   // 设
        {QChar(0x7F6E), QStringLiteral("zhi")},   // 置
        {QChar(0x7CFB), QStringLiteral("xi")},    // 系
        {QChar(0x7EDF), QStringLiteral("tong")},  // 统
        {QChar(0x8BBF), QStringLiteral("fang")},  // 访
        {QChar(0x8FBE), QStringLiteral("da")},    // 达
        {QChar(0x673A), QStringLiteral("ji")},    // 机
        {QChar(0x542F), QStringLiteral("qi")},    // 启
        {QChar(0x52A8), QStringLiteral("dong")},  // 动
        {QChar(0x53F0), QStringLiteral("tai")},   // 台
        {QChar(0x5F00), QStringLiteral("kai")},   // 开
        {QChar(0x59CB), QStringLiteral("shi")},   // 始
        {QChar(0x6D4F), QStringLiteral("liu")},   // 浏
        {QChar(0x89C8), QStringLiteral("lan")},   // 览
        {QChar(0x8BB0), QStringLiteral("ji")},    // 记
        {QChar(0x4E8B), QStringLiteral("shi")},   // 事
        {QChar(0x672C), QStringLiteral("ben")},   // 本
        {QChar(0x4EFB), QStringLiteral("ren")},   // 任
        {QChar(0x52A1), QStringLiteral("wu")},    // 务
        {QChar(0x7BA1), QStringLiteral("guan")},  // 管
        {QChar(0x7406), QStringLiteral("li")},    // 理
        {QChar(0x63A7), QStringLiteral("kong")},  // 控
        {QChar(0x5236), QStringLiteral("zhi")},   // 制
        {QChar(0x4E2D), QStringLiteral("zhong")}, // 中
        {QChar(0x5FC3), QStringLiteral("xin")},   // 心
        {QChar(0x90AE), QStringLiteral("you")},   // 邮
        {QChar(0x7BB1), QStringLiteral("xiang")}, // 箱
        {QChar(0x65E5), QStringLiteral("ri")},    // 日
        {QChar(0x5386), QStringLiteral("li")},    // 历
        {QChar(0x65F6), QStringLiteral("shi")},   // 时
        {QChar(0x949F), QStringLiteral("zhong")}, // 钟
        {QChar(0x95F9), QStringLiteral("nao")},   // 闹
        {QChar(0x76F8), QStringLiteral("xiang")}, // 相
        {QChar(0x518C), QStringLiteral("ce")},    // 册
        {QChar(0x7167), QStringLiteral("zhao")},  // 照
        {QChar(0x7247), QStringLiteral("pian")},  // 片
        {QChar(0x5C4F), QStringLiteral("ping")},  // 屏
        {QChar(0x622A), QStringLiteral("jie")},   // 截
        {QChar(0x8D34), QStringLiteral("tie")},   // 贴
        {QChar(0x6E38), QStringLiteral("you")},   // 游
        {QChar(0x620F), QStringLiteral("xi")},    // 戏
        {QChar(0x5E73), QStringLiteral("ping")},  // 平
        {QChar(0x52A9), QStringLiteral("zhu")},   // 助
        {QChar(0x624B), QStringLiteral("shou")},  // 手
        {QChar(0x52A0), QStringLiteral("jia")},   // 加
        {QChar(0x901F), QStringLiteral("su")},    // 速
        {QChar(0x795E), QStringLiteral("shen")},  // 神
        {QChar(0x8054), QStringLiteral("lian")},  // 联
        {QChar(0x76DF), QStringLiteral("meng")},  // 盟
        {QChar(0x82F1), QStringLiteral("ying")},  // 英
        {QChar(0x96C4), QStringLiteral("xiong")}, // 雄
        {QChar(0x738B), QStringLiteral("wang")},  // 王
        {QChar(0x8005), QStringLiteral("zhe")},   // 者
        {QChar(0x8363), QStringLiteral("rong")},  // 荣
        {QChar(0x8000), QStringLiteral("yao")},   // 耀
        {QChar(0x539F), QStringLiteral("yuan")},  // 原
        {QChar(0x5D29), QStringLiteral("beng")},  // 崩
        {QChar(0x574F), QStringLiteral("huai")},  // 坏
        {QChar(0x94C1), QStringLiteral("tie")},   // 铁
        {QChar(0x9053), QStringLiteral("dao")},   // 道
        {QChar(0x5DE5), QStringLiteral("gong")},  // 工
        {QChar(0x5177), QStringLiteral("ju")},    // 具
        {QChar(0x53D1), QStringLiteral("fa")},    // 发
        {QChar(0x4EE3), QStringLiteral("dai")},   // 代
        {QChar(0x7801), QStringLiteral("ma")},    // 码
        {QChar(0x7F16), QStringLiteral("bian")},  // 编
        {QChar(0x8F91), QStringLiteral("ji")},    // 辑
        {QChar(0x7B14), QStringLiteral("bi")},    // 笔
        {QChar(0x601D), QStringLiteral("si")},    // 思
        {QChar(0x7EF4), QStringLiteral("wei")},   // 维
        {QChar(0x5BFC), QStringLiteral("dao")},   // 导
        {QChar(0x7FFB), QStringLiteral("fan")},   // 翻
        {QChar(0x8BD1), QStringLiteral("yi")},    // 译
        {QChar(0x8BCD), QStringLiteral("ci")},    // 词
        {QChar(0x5178), QStringLiteral("dian")},  // 典
        {QChar(0x8F93), QStringLiteral("shu")},   // 输
        {QChar(0x5165), QStringLiteral("ru")},    // 入
        {QChar(0x6CD5), QStringLiteral("fa")},    // 法
        {QChar(0x641C), QStringLiteral("sou")},   // 搜
        {QChar(0x538B), QStringLiteral("ya")},    // 压
        {QChar(0x7F29), QStringLiteral("suo")},   // 缩
        {QChar(0x89E3), QStringLiteral("jie")},   // 解
        {QChar(0x8FDC), QStringLiteral("yuan")},  // 远
        {QChar(0x7A0B), QStringLiteral("cheng")}, // 程
        {QChar(0x684C), QStringLiteral("zhuo")},  // 桌
        {QChar(0x9762), QStringLiteral("mian")},  // 面
        {QChar(0x5411), QStringLiteral("xiang")}, // 向
        {QChar(0x8475), QStringLiteral("kui")},   // 葵
        {QChar(0x58C1), QStringLiteral("bi")},    // 壁
        {QChar(0x7EB8), QStringLiteral("zhi")},   // 纸
        {QChar(0x5F15), QStringLiteral("yin")},   // 引
        {QChar(0x64CE), QStringLiteral("qing")},  // 擎
        {QChar(0x9A71), QStringLiteral("qu")},    // 驱
        {QChar(0x7F57), QStringLiteral("luo")},   // 罗
        {QChar(0x6280), QStringLiteral("ji")},    // 技
        {QChar(0x5546), QStringLiteral("shang")}, // 商
        {QChar(0x5E97), QStringLiteral("dian")},  // 店
        {QChar(0x5E94), QStringLiteral("ying")},  // 应
        {QChar(0x7528), QStringLiteral("yong")},  // 用
        {QChar(0x5E8F), QStringLiteral("xu")},    // 序
        {QChar(0x575E), QStringLiteral("wu")},    // 坞
        {QChar(0x83DC), QStringLiteral("cai")},   // 菜
        {QChar(0x5355), QStringLiteral("dan")},   // 单
        {QChar(0x680F), QStringLiteral("lan")},   // 栏
        {QChar(0x5B89), QStringLiteral("an")},    // 安
        {QChar(0x5168), QStringLiteral("quan")},  // 全
        {QChar(0x536B), QStringLiteral("wei")},   // 卫
        {QChar(0x58EB), QStringLiteral("shi")},   // 士
        {QChar(0x706B), QStringLiteral("huo")},   // 火
        {QChar(0x7ED2), QStringLiteral("rong")},  // 绒
        {QChar(0x6740), QStringLiteral("sha")},   // 杀
        {QChar(0x6BD2), QStringLiteral("du")},    // 毒
        {QChar(0x6E05), QStringLiteral("qing")},  // 清
        {QChar(0x84DD), QStringLiteral("lan")},   // 蓝
        {QChar(0x58F0), QStringLiteral("sheng")}, // 声
        {QChar(0x9EA6), QStringLiteral("mai")},   // 麦
        {QChar(0x98CE), QStringLiteral("feng")},  // 风
        {QChar(0x64AD), QStringLiteral("bo")},    // 播
        {QChar(0x653E), QStringLiteral("fang")},  // 放
        {QChar(0x5FEB), QStringLiteral("kuai")},  // 快
        {QChar(0x5C0F), QStringLiteral("xiao")},  // 小
        {QChar(0x7EA2), QStringLiteral("hong")},  // 红
        {QChar(0x8C46), QStringLiteral("dou")},   // 豆
        {QChar(0x5305), QStringLiteral("bao")},   // 包
        {QChar(0x667A), QStringLiteral("zhi")},   // 智
        {QChar(0x8C31), QStringLiteral("pu")},    // 谱
        {QChar(0x901A), QStringLiteral("tong")},  // 通
        {QChar(0x4E49), QStringLiteral("yi")},    // 义
        {QChar(0x5343), QStringLiteral("qian")},  // 千
        {QChar(0x95EE), QStringLiteral("wen")},   // 问
        {QChar(0x79D8), QStringLiteral("mi")},    // 秘
        {QChar(0x5854), QStringLiteral("ta")},    // 塔
        {QChar(0x6781), QStringLiteral("ji")},    // 极
        {QChar(0x5BA2), QStringLiteral("ke")},    // 客
        {QChar(0x4F01), QStringLiteral("qi")},    // 企
        {QChar(0x4E1A), QStringLiteral("ye")},    // 业
        {QChar(0x4F1A), QStringLiteral("hui")},   // 会
        {QChar(0x8BAE), QStringLiteral("yi")},    // 议
        {QChar(0x4F34), QStringLiteral("ban")},   // 伴
        {QChar(0x4FA3), QStringLiteral("lv")},    // 侣
        {QChar(0x5B98), QStringLiteral("guan")},  // 官
        {QChar(0x65B9), QStringLiteral("fang")},  // 方
        {QChar(0x6237), QStringLiteral("hu")},    // 户
        {QChar(0x76D2), QStringLiteral("he")},    // 盒
        {QChar(0x5B50), QStringLiteral("zi")},    // 子
        {QChar(0x5B9D), QStringLiteral("bao")},   // 宝
        {QChar(0x7248), QStringLiteral("ban")},   // 版
    };
    return kMap;
}

QChar charInitial(QChar ch)
{
    const auto& map = fullPinyinMap();
    const auto it = map.constFind(ch);
    if (it != map.constEnd() && !it->isEmpty()) {
        return it->at(0);
    }

    const ushort u = ch.unicode();
    if (u < 0x4E00 || u > 0x9FFF) {
        return {};
    }

    static QMutex cacheMutex;
    static QHash<ushort, QChar> cache;
    {
        QMutexLocker lock(&cacheMutex);
        const auto cit = cache.constFind(u);
        if (cit != cache.constEnd()) {
            return *cit;
        }
    }

    QChar res;
#ifdef _WIN32
    // 全量 20,000+ 汉字按 Windows 原生 zh-CN 拼音序二分查找首字母（零外部词库）
    struct Boundary {
        char letter;
        wchar_t hanzi;
    };
    static constexpr std::array<Boundary, 23> kBoundaries = {{
        {'a', L'\u963F'}, {'b', L'\u82AD'}, {'c', L'\u64E6'}, {'d', L'\u642D'},
        {'e', L'\u86FE'}, {'f', L'\u53D1'}, {'g', L'\u5676'}, {'h', L'\u54C8'},
        {'j', L'\u51FB'}, {'k', L'\u5580'}, {'l', L'\u5783'}, {'m', L'\u5988'},
        {'n', L'\u62FF'}, {'o', L'\u54E6'}, {'p', L'\u556A'}, {'q', L'\u671F'},
        {'r', L'\u7136'}, {'s', L'\u6492'}, {'t', L'\u584C'}, {'w', L'\u6316'},
        {'x', L'\u6614'}, {'y', L'\u538B'}, {'z', L'\u531D'},
    }};

    const wchar_t wch = static_cast<wchar_t>(u);
    int lo = 0;
    int hi = static_cast<int>(kBoundaries.size()) - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) >> 1;
        const int cmp = CompareStringEx(L"zh-CN", 0, &wch, 1, &kBoundaries[mid].hanzi, 1,
                                        nullptr, nullptr, 0);
        if (cmp == CSTR_GREATER_THAN || cmp == CSTR_EQUAL) {
            res = QChar::fromLatin1(kBoundaries[mid].letter);
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
#endif

    {
        QMutexLocker lock(&cacheMutex);
        if (cache.size() > 4096) {
            cache.clear();
        }
        cache.insert(u, res);
    }
    return res;
}

} // namespace

PinyinSearch::Index PinyinSearch::buildIndex(const QString& text)
{
    static QMutex indexMutex;
    static QHash<QString, Index> indexCache;
    {
        QMutexLocker lock(&indexMutex);
        const auto it = indexCache.constFind(text);
        if (it != indexCache.constEnd()) {
            return *it;
        }
    }

    Index idx;
    idx.lower = text.toLower();

    // 英文单词/驼峰首字母（如 Visual Studio Code -> vsc）
    static const QRegularExpression kWordRe(QStringLiteral("[A-Za-z][a-z]*|[0-9]+"));
    auto mit = kWordRe.globalMatch(text);
    while (mit.hasNext()) {
        const QString w = mit.next().captured(0);
        if (!w.isEmpty()) {
            idx.engInit.append(w.at(0).toLower());
        }
    }

    const auto& map = fullPinyinMap();
    for (const QChar ch : text) {
        const ushort u = ch.unicode();
        if (u >= 0x4E00 && u <= 0x9FFF) {
            const QChar ini = charInitial(ch);
            if (!ini.isNull()) {
                idx.initials.append(ini);
            }
            const auto it = map.constFind(ch);
            if (it != map.constEnd()) {
                idx.full.append(*it);
            } else if (!ini.isNull()) {
                idx.full.append(ini);
            }
        } else if (ch.isLetterOrNumber() && u < 128) {
            const QChar lc = ch.toLower();
            idx.initials.append(lc);
            idx.full.append(lc);
        }
    }

    {
        QMutexLocker lock(&indexMutex);
        if (indexCache.size() > 2048) {
            indexCache.clear();
        }
        indexCache.insert(text, idx);
    }
    return idx;
}

int PinyinSearch::score(const QString& text, const QString& query)
{
    const QString q = query.trimmed().toLower();
    if (q.isEmpty()) {
        return 1;
    }
    const Index idx = buildIndex(text);
    if (idx.lower == q) return 100;
    if (idx.lower.startsWith(q)) return 90;
    if (idx.engInit.startsWith(q) && !idx.engInit.isEmpty()) return 82;
    if (idx.initials.startsWith(q) && !idx.initials.isEmpty()) return 80;
    if (idx.full.startsWith(q) && !idx.full.isEmpty()) return 78;
    if (idx.lower.contains(q)) return 75;
    if (idx.initials.contains(q) && !idx.initials.isEmpty()) return 65;
    if (idx.full.contains(q) && !idx.full.isEmpty()) return 60;

    // 子序列容错匹配（如 wxk -> 微信开发者工具）
    if (q.size() >= 2 && !idx.initials.isEmpty()) {
        int qi = 0;
        for (int i = 0; i < idx.initials.size() && qi < q.size(); ++i) {
            if (idx.initials.at(i) == q.at(qi)) {
                ++qi;
            }
        }
        if (qi == q.size()) {
            return 45;
        }
    }
    return 0;
}

} // namespace macglass
