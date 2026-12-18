#include "backend.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>

namespace {
struct Entry { QString en, hi, roman, mr, mrRoman; };
// en|hi|roman|mr|mrRoman — empty mr means Marathi uses the Hindi form
// (true for a large shared Devanagari vocabulary); empty mrRoman means
// it romanises the same. Hand-authored common vocabulary + phrases.
const QVector<Entry>& entries() {
    static const QVector<Entry> list = [] {
        QVector<Entry> v;
        const QString raw = QStringLiteral(R"DICT(
hello|नमस्ते|namaste||
hi|नमस्ते|namaste||
good morning|सुप्रभात|suprabhaat||
good afternoon|नमस्कार|namaskaar||
good evening|शुभ संध्या|shubh sandhya|शुभ संध्याकाळ|shubh sandhyakaal
good night|शुभ रात्रि|shubh raatri|शुभ रात्री|shubh raatri
thank you|धन्यवाद|dhanyavaad|धन्यवाद|dhanyavaad
thanks|धन्यवाद|dhanyavaad||
please|कृपया|kripaya||
sorry|माफ़ कीजिए|maaf keejiye|माफ करा|maaf karaa
excuse me|माफ़ कीजिए|maaf keejiye|माफ करा|maaf karaa
yes|हाँ|haan|हो|ho
no|नहीं|nahin|नाही|naahi
okay|ठीक है|theek hai|ठीक आहे|theek aahe
welcome|स्वागत है|svaagat hai|स्वागत आहे|svaagat aahe
goodbye|अलविदा|alvida|निरोप घेतो|nirop gheto
see you later|फिर मिलेंगे|phir milenge|पुन्हा भेटू|punhaa bhetu
how are you|आप कैसे हैं|aap kaise hain|तुम्ही कसे आहात|tumhi kase aahaat
i am fine|मैं ठीक हूँ|main theek hoon|मी ठीक आहे|mee theek aahe
what is your name|आपका नाम क्या है|aapka naam kya hai|तुमचं नाव काय आहे|tumcha naav kaay aahe
my name is|मेरा नाम है|mera naam hai|माझं नाव आहे|maaza naav aahe
where is|कहाँ है|kahaan hai|कुठे आहे|kuthe aahe
how much|कितना|kitna|किती|kiti
how many|कितने|kitne|किती|kiti
i love you|मैं तुमसे प्रेम करता हूँ|main tumse prem karta hoon|मी तुझ्यावर प्रेम करतो|mee tujhyaavar prem karto
happy birthday|जन्मदिन मुबारक|janmadin mubaarak|वाढदिवसाच्या शुभेच्छा|vaadhdivsaachya shubhechha
congratulations|बधाई हो|badhaai ho|अभिनंदन|abhinandan
good luck|शुभकामनाएँ|shubhkaamnayen|शुभेच्छा|shubhechha
take care|ध्यान रखना|dhyaan rakhna|काळजी घ्या|kaalji ghyaa
i understand|मैं समझता हूँ|main samajhta hoon|मला समजतं|malaa samajta
i do not understand|मैं नहीं समझता|main nahin samajhta|मला समजत नाही|malaa samajat naahi
speak slowly|धीरे बोलिए|dheere boliye|हळू बोला|halu bolaa
help me|मेरी मदद कीजिए|meri madad keejiye|मला मदत करा|malaa madat karaa
i|मैं|main|मी|mee
you|तुम|tum|तू|tu
he|वह|vah|तो|to
she|वह|vah|ती|ti
we|हम|ham|आम्ही|aamhi
they|वे|ve|ते|te
my|मेरा|mera|माझा|maazaa
your|तुम्हारा|tumhaara|तुझा|tujhaa
this|यह|yah|हे|he
that|वह|vah|ते|te
here|यहाँ|yahaan|इथे|ithe
there|वहाँ|vahaan|तिथे|tithe
what|क्या|kya|काय|kaay
who|कौन|kaun|कोण|kon
where|कहाँ|kahaan|कुठे|kuthe
when|कब|kab|केव्हा|kevhaa
why|क्यों|kyon|का|kaa
how|कैसे|kaise|कसे|kase
which|कौन सा|kaun sa|कोणता|kontaa
and|और|aur|आणि|aani
or|या|ya|किंवा|kinvaa
but|लेकिन|lekin|पण|pan
because|क्योंकि|kyonki|कारण|kaaran
if|अगर|agar|जर|jar
also|भी|bhi|सुद्धा|suddhaa
very|बहुत|bahut|खूप|khoop
much|बहुत|bahut|खूप|khoop
many|बहुत|bahut|बरेच|barech
little|थोड़ा|thoda|थोडं|thoda
all|सब|sab|सर्व|sarva
some|कुछ|kuchh|काही|kaahi
any|कोई|koi|कोणतेही|kontehi
every|हर|har|प्रत्येक|pratyek
other|दूसरा|doosra|इतर|itar
same|वही|vahi|तेच|tech
more|और|aur|अजून|ajoon
less|कम|kam||
now|अभी|abhi|आता|aataa
later|बाद में|baad mein|नंतर|nantar
today|आज|aaj||
tomorrow|कल|kal|उद्या|udyaa
yesterday|कल|kal|काल|kaal
morning|सुबह|subah|सकाळ|sakaal
afternoon|दोपहर|dopahar|दुपार|dupaar
evening|शाम|shaam|संध्याकाळ|sandhyakaal
night|रात|raat|रात्र|raatra
day|दिन|din|दिवस|divas
week|हफ़्ता|hafta|आठवडा|aathavdaa
month|महीना|maheena|महिना|mahinaa
year|वर्ष|varsh|वर्ष|varsha
time|समय|samay|वेळ|vel
hour|घंटा|ghanta|तास|taas
minute|मिनट|minat||
always|हमेशा|hamesha|नेहमी|nehmi
never|कभी नहीं|kabhi nahin|कधीच नाही|kadhich naahi
sometimes|कभी कभी|kabhi kabhi|कधी कधी|kadhi kadhi
soon|जल्दी|jaldi|लवकर|lavkar
early|जल्दी|jaldi|लवकर|lavkar
late|देर|der|उशीर|usheer
monday|सोमवार|somvaar||
tuesday|मंगलवार|mangalvaar||
wednesday|बुधवार|budhvaar||
thursday|गुरुवार|guruvaar||
friday|शुक्रवार|shukravaar||
saturday|शनिवार|shanivaar||
sunday|रविवार|ravivaar||
zero|शून्य|shoonya||
one|एक|ek||
two|दो|do|दोन|don
three|तीन|teen||
four|चार|chaar||
five|पाँच|paanch|पाच|paach
six|छह|chhah|सहा|sahaa
seven|सात|saat||
eight|आठ|aath||
nine|नौ|nau|नऊ|nau
ten|दस|das|दहा|dahaa
eleven|ग्यारह|gyaarah|अकरा|akraa
twelve|बारह|baarah|बारा|baaraa
twenty|बीस|bees|वीस|vees
thirty|तीस|tees||
forty|चालीस|chaalees|चाळीस|chaalees
fifty|पचास|pachaas|पन्नास|pannaas
hundred|सौ|sau|शंभर|shambhar
thousand|हज़ार|hazaar||
first|पहला|pahla|पहिला|pahilaa
second|दूसरा|doosra|दुसरा|dusraa
third|तीसरा|teesra|तिसरा|tisraa
man|आदमी|aadmi|माणूस|maanoos
woman|महिला|mahila|स्त्री|stree
boy|लड़का|ladka|मुलगा|mulgaa
girl|लड़की|ladki|मुलगी|mulgi
child|बच्चा|bachcha|मूल|mool
children|बच्चे|bachche|मुलं|mula
friend|दोस्त|dost|मित्र|mitra
family|परिवार|parivaar|कुटुंब|kutumb
mother|माँ|maan|आई|aai
father|पिता|pita|वडील|vadeel
brother|भाई|bhaai|भाऊ|bhaau
sister|बहन|bahan|बहीण|baheen
son|बेटा|beta|मुलगा|mulgaa
daughter|बेटी|beti|मुलगी|mulgi
husband|पति|pati|नवरा|navraa
wife|पत्नी|patni|बायको|baayko
teacher|शिक्षक|shikshak||
student|छात्र|chhaatra|विद्यार्थी|vidyaarthi
doctor|डॉक्टर|doctor||
people|लोग|log|लोक|lok
name|नाम|naam|नाव|naav
house|घर|ghar||
home|घर|ghar||
room|कमरा|kamra|खोली|kholi
door|दरवाज़ा|darvaaza|दार|daar
window|खिड़की|khidki||
school|विद्यालय|vidyaalay|शाळा|shaalaa
book|किताब|kitaab|पुस्तक|pustak
pen|कलम|kalam||
paper|काग़ज़|kaagaz|कागद|kaagad
phone|फ़ोन|phone||
computer|कंप्यूटर|computer|संगणक|sanganak
car|गाड़ी|gaadi||
bus|बस|bas||
train|रेलगाड़ी|relgaadi|रेल्वे|relve
road|सड़क|sadak|रस्ता|rastaa
city|शहर|shahar||
village|गाँव|gaanv|गाव|gaav
market|बाज़ार|baazaar||
shop|दुकान|dukaan||
money|पैसा|paisa|पैसे|paise
price|कीमत|keemat||
water|पानी|paani||
food|खाना|khaana|जेवण|jevan
tea|चाय|chaay|चहा|chahaa
coffee|कॉफ़ी|coffee||
milk|दूध|doodh||
bread|रोटी|roti|भाकरी|bhaakri
rice|चावल|chaaval|तांदूळ|taandool
fruit|फल|phal||
apple|सेब|seb|सफरचंद|safarchand
mango|आम|aam|आंबा|aambaa
banana|केला|kela|केळं|kela
vegetable|सब्ज़ी|sabzi|भाजी|bhaaji
salt|नमक|namak|मीठ|meeth
sugar|चीनी|cheeni|साखर|saakhar
breakfast|नाश्ता|naashta||
lunch|दोपहर का खाना|dopahar ka khaana|दुपारचं जेवण|dupaarcha jevan
dinner|रात का खाना|raat ka khaana|रात्रीचं जेवण|raatricha jevan
sun|सूरज|sooraj|सूर्य|soorya
moon|चाँद|chaand|चंद्र|chandra
rain|बारिश|baarish|पाऊस|paaus
tree|पेड़|ped|झाड|jhaad
flower|फूल|phool||
river|नदी|nadi||
mountain|पहाड़|pahaad|डोंगर|dongar
sea|समुद्र|samudra||
sky|आकाश|aakaash||
earth|धरती|dharti|पृथ्वी|prithvi
fire|आग|aag||
wind|हवा|hava|वारा|vaaraa
dog|कुत्ता|kutta||
cat|बिल्ली|billi|मांजर|maanjar
bird|पक्षी|pakshi||
fish|मछली|machhli|मासा|maasaa
horse|घोड़ा|ghoda||
cow|गाय|gaay||
elephant|हाथी|haathi|हत्ती|hatti
good|अच्छा|achha|चांगला|chaanglaa
bad|बुरा|bura|वाईट|vaait
big|बड़ा|bada|मोठा|mothaa
small|छोटा|chhota|लहान|lahaan
new|नया|naya|नवीन|naveen
old|पुराना|puraana|जुना|junaa
hot|गरम|garam||
cold|ठंडा|thanda|थंड|thanda
warm|गरम|garam|उबदार|ubdaar
fast|तेज़|tez|जलद|jalad
slow|धीरे|dheere|हळू|halu
happy|खुश|khush|आनंदी|aanandi
sad|उदास|udaas|दुःखी|duhkhi
beautiful|सुंदर|sundar||
strong|मज़बूत|mazboot|बळकट|balkat
weak|कमज़ोर|kamzor|दुर्बळ|durbal
easy|आसान|aasaan|सोपा|sopaa
difficult|कठिन|kathin|कठीण|katheen
important|महत्वपूर्ण|mahatvapoorn||
free|मुफ़्त|muft|मोफत|mofat
open|खुला|khula|उघडा|ughdaa
closed|बंद|band||
right|सही|sahi|बरोबर|barobar
wrong|गलत|galat|चुकीचा|chukichaa
true|सच|sach|खरा|kharaa
false|झूठ|jhooth|खोटा|khotaa
clean|साफ़|saaf|स्वच्छ|svachha
dirty|गंदा|ganda|घाणेरडा|ghaanerdaa
cheap|सस्ता|sasta|स्वस्त|svasta
expensive|महंगा|mahanga|महाग|mahaag
near|पास|paas|जवळ|javal
far|दूर|door||
left|बायाँ|baayaan|डावा|daavaa
right side|दायाँ|daayaan|उजवा|ujvaa
up|ऊपर|oopar|वर|var
down|नीचे|neeche|खाली|khaali
inside|अंदर|andar|आत|aat
outside|बाहर|baahar||
front|सामने|saamne|समोर|samor
behind|पीछे|peeche|मागे|maage
red|लाल|laal||
blue|नीला|neela|निळा|nilaa
green|हरा|hara|हिरवा|hirvaa
yellow|पीला|peela|पिवळा|pivlaa
white|सफ़ेद|safed|पांढरा|paandhraa
black|काला|kaala||
orange|नारंगी|naarangi|केशरी|keshri
pink|गुलाबी|gulaabi||
brown|भूरा|bhoora|तपकिरी|tapkiri
go|जाना|jaana|जाणे|jaane
come|आना|aana|येणे|yene
eat|खाना|khaana|खाणे|khaane
drink|पीना|peena|पिणे|pine
read|पढ़ना|padhna|वाचणे|vaachne
write|लिखना|likhna|लिहिणे|lihine
speak|बोलना|bolna|बोलणे|bolne
listen|सुनना|sunna|ऐकणे|aikne
see|देखना|dekhna|पाहणे|paahne
hear|सुनना|sunna|ऐकणे|aikne
walk|चलना|chalna|चालणे|chaalne
run|दौड़ना|daudna|धावणे|dhaavne
sleep|सोना|sona|झोपणे|jhopne
wake up|जागना|jaagna|उठणे|uthne
sit|बैठना|baithna|बसणे|basne
stand|खड़ा होना|khada hona|उभं राहणे|ubha raahne
give|देना|dena|देणे|dene
take|लेना|lena|घेणे|ghene
buy|खरीदना|khareedna|विकत घेणे|vikat ghene
sell|बेचना|bechna|विकणे|vikne
work|काम|kaam||
play|खेलना|khelna|खेळणे|khelne
learn|सीखना|seekhna|शिकणे|shikne
teach|सिखाना|sikhaana|शिकवणे|shikavne
love|प्रेम|prem||
like|पसंद|pasand|आवड|aavad
want|चाहना|chaahna|हवं|hava
need|ज़रूरत|zaroorat|गरज|garaj
know|जानना|jaanna|माहीत|maahit
think|सोचना|sochna|विचार करणे|vichaar karne
help|मदद|madad||
wait|इंतज़ार|intazaar|वाट पाहणे|vaat paahne
stop|रुकना|rukna|थांबणे|thaambne
start|शुरू|shuroo|सुरू|suroo
finish|ख़त्म|khatm|संपणे|sampne
language|भाषा|bhaasha||
word|शब्द|shabd||
question|प्रश्न|prashn||
answer|उत्तर|uttar||
story|कहानी|kahaani|गोष्ट|gosht
song|गीत|geet|गाणं|gaana
music|संगीत|sangeet||
movie|फ़िल्म|film|चित्रपट|chitrapat
health|स्वास्थ्य|svaasthya|आरोग्य|aarogya
hospital|अस्पताल|aspataal|रुग्णालय|rugnaalay
medicine|दवा|dava|औषध|aushadh
pain|दर्द|dard|वेदना|vednaa
tired|थका|thaka|दमलेला|damlelaa
hungry|भूखा|bhookha|भुकेलेला|bhukelelaa
thirsty|प्यासा|pyaasa|तहानलेला|tahaanlelaa
weather|मौसम|mausam|हवामान|havaamaan
winter|सर्दी|sardi|हिवाळा|hivaalaa
summer|गर्मी|garmi|उन्हाळा|unhaalaa
spring|बसंत|basant||
autumn|पतझड़|patjhad|शरद|sharad
airport|हवाई अड्डा|havaai adda|विमानतळ|vimaantal
station|स्टेशन|station|स्थानक|sthaanak
hotel|होटल|hotel||
ticket|टिकट|tikat|तिकीट|tikeet
map|नक्शा|naksha||
key|चाबी|chaabi|किल्ली|killi
bag|बैग|bag|पिशवी|pishvi
clothes|कपड़े|kapde||
shoes|जूते|joote|बूट|boot
eye|आँख|aankh|डोळा|dolaa
hand|हाथ|haath||
head|सिर|sir|डोकं|doka
heart|दिल|dil|हृदय|hriday
body|शरीर|shareer||
life|ज़िंदगी|zindagi|आयुष्य|aayushya
world|दुनिया|duniya|जग|jag
country|देश|desh||
india|भारत|bhaarat||
hindi|हिंदी|hindi||
marathi|मराठी|maraathi||
english|अंग्रेज़ी|angrezi|इंग्रजी|ingraji
friendship|दोस्ती|dosti|मैत्री|maitri
peace|शांति|shaanti||
truth|सत्य|satya||
dream|सपना|sapna|स्वप्न|svapna
hope|उम्मीद|ummeed|आशा|aashaa
fear|डर|dar|भीती|bheeti
anger|गुस्सा|gussa|राग|raag
joy|खुशी|khushi|आनंद|aanand
)DICT");
        for (const QString& line : raw.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            QStringList p = line.split(QLatin1Char('|'));
            while (p.size() < 5) p << QString();
            Entry e{p[0].trimmed(), p[1].trimmed(), p[2].trimmed(),
                    p[3].trimmed(), p[4].trimmed()};
            if (e.mr.isEmpty()) e.mr = e.hi;
            if (e.mrRoman.isEmpty()) e.mrRoman = e.roman;
            v << e;
        }
        return v;
    }();
    return list;
}
QString field(const Entry& e, const QString& lang) {
    if (lang == QStringLiteral("hi")) return e.hi;
    if (lang == QStringLiteral("mr")) return e.mr;
    return e.en;
}
QString romanOf(const Entry& e, const QString& lang) {
    if (lang == QStringLiteral("mr")) return e.mrRoman;
    if (lang == QStringLiteral("hi")) return e.roman;
    return QString();
}
// Lookup maps per source language. English keys are lower-case phrases;
// hi/mr keys are Devanagari, and romanised spellings are accepted too
// (first entry wins so "kal" -> tomorrow/yesterday stays deterministic:
// the earlier dictionary entry is the answer, ambiguity is real).
const QHash<QString, int>& indexFor(const QString& lang) {
    static QHash<QString, QHash<QString, int>> cache;
    auto it = cache.find(lang);
    if (it != cache.end()) return it.value();
    QHash<QString, int> m;
    const auto& list = entries();
    for (int i = 0; i < list.size(); ++i) {
        QString key = field(list[i], lang).toLower();
        if (!m.contains(key)) m.insert(key, i);
        if (lang != QStringLiteral("en")) {
            QString r = romanOf(list[i], lang).toLower();
            if (!r.isEmpty() && !m.contains(r)) m.insert(r, i);
        }
    }
    return cache.insert(lang, m).value();
}
bool isPunctOnly(const QString& w) {
    for (QChar c : w) if (c.isLetterOrNumber()) return false;
    return !w.isEmpty();
}
} // namespace

TranslateBackend::TranslateBackend(QObject* parent) : QObject(parent) {
    QSettings st;
    auto load = [&](const QString& key) {
        QVariantList out;
        QJsonDocument doc = QJsonDocument::fromJson(st.value(key).toString().toUtf8());
        for (const QJsonValue& v : doc.array()) {
            QJsonObject o = v.toObject();
            out << QVariantMap{{QStringLiteral("source"), o.value("source").toString()},
                {QStringLiteral("target"), o.value("target").toString()},
                {QStringLiteral("from"), o.value("from").toString()},
                {QStringLiteral("to"), o.value("to").toString()}};
        }
        return out;
    };
    m_history = load(QStringLiteral("history"));
    m_favourites = load(QStringLiteral("favourites"));
}
void TranslateBackend::save() const {
    QSettings st;
    auto dump = [&](const QString& key, const QVariantList& list) {
        QJsonArray arr;
        for (const QVariant& v : list) {
            QVariantMap m = v.toMap(); QJsonObject o;
            o["source"] = m.value("source").toString();
            o["target"] = m.value("target").toString();
            o["from"] = m.value("from").toString();
            o["to"] = m.value("to").toString();
            arr << o;
        }
        st.setValue(key, QString::fromUtf8(
            QJsonDocument(arr).toJson(QJsonDocument::Compact)));
    };
    dump(QStringLiteral("history"), m_history);
    dump(QStringLiteral("favourites"), m_favourites);
}
int TranslateBackend::entryCount() const { return int(entries().size()); }
int TranslateBackend::phraseCount() const {
    int n = 0;
    for (const Entry& e : entries()) if (e.en.contains(QLatin1Char(' '))) ++n;
    return n;
}
QVariant TranslateBackend::translateEx(const QString& text, const QString& from,
                                       const QString& to) const {
    QStringList tokens = text.trimmed().split(
        QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    const QHash<QString, int>& idx = indexFor(from);
    QStringList out, romanOut, unknown;
    QVariantList words;
    int known = 0, total = 0;
    static const QRegularExpression trail(QStringLiteral("[.,!?;:\"']+$"));
    static const QRegularExpression lead(QStringLiteral("^[\"'(]+"));
    for (int i = 0; i < tokens.size();) {
        // Greedy longest phrase (up to 4 words), punctuation stripped
        // from the edges of the span and re-attached afterwards.
        bool matched = false;
        for (int len = qMin(4, int(tokens.size()) - i); len >= 1; --len) {
            QString span = tokens.mid(i, len).join(QLatin1Char(' '));
            QString core = span;
            core.remove(lead); core.remove(trail);
            auto it = idx.constFind(core.toLower());
            if (it == idx.constEnd()) continue;
            const Entry& e = entries()[it.value()];
            QString target = field(e, to);
            // Capitalise sentence-initial English output.
            if (to == QStringLiteral("en") && i == 0 && !target.isEmpty())
                target[0] = target[0].toUpper();
            QString suffix = span.mid(span.indexOf(core) + core.size());
            out << target + suffix;
            QString r = romanOf(e, to);
            if (!r.isEmpty()) romanOut << r;
            words << QVariantMap{{QStringLiteral("source"), span},
                {QStringLiteral("target"), target + suffix},
                {QStringLiteral("roman"), r}, {QStringLiteral("known"), true}};
            ++known; ++total; i += len; matched = true; break;
        }
        if (matched) continue;
        QString raw = tokens[i++];
        if (isPunctOnly(raw)) {
            if (!out.isEmpty()) out.last() += raw;
            else out << raw;
            continue;
        }
        // Numbers pass through untouched and count as known.
        bool isNum = false; raw.toDouble(&isNum);
        if (isNum) {
            out << raw; romanOut << raw;
            words << QVariantMap{{QStringLiteral("source"), raw},
                {QStringLiteral("target"), raw}, {QStringLiteral("roman"), raw},
                {QStringLiteral("known"), true}};
            ++known; ++total; continue;
        }
        out << QStringLiteral("[?") + raw + QStringLiteral("]");
        unknown << raw;
        words << QVariantMap{{QStringLiteral("source"), raw},
            {QStringLiteral("target"), QStringLiteral("[?") + raw + QStringLiteral("]")},
            {QStringLiteral("roman"), QString()}, {QStringLiteral("known"), false}};
        ++total;
    }
    return QVariant(QVariantMap{
        {QStringLiteral("result"), out.join(QLatin1Char(' '))},
        {QStringLiteral("roman"), romanOut.join(QLatin1Char(' '))},
        {QStringLiteral("known"), known}, {QStringLiteral("total"), total},
        {QStringLiteral("words"), words}, {QStringLiteral("unknown"), unknown}});
}
QVariant TranslateBackend::translate(const QString& text, bool toHindi) const {
    return translateEx(text, toHindi ? QStringLiteral("en") : QStringLiteral("hi"),
                       toHindi ? QStringLiteral("hi") : QStringLiteral("en"));
}
QVariant TranslateBackend::suggest(const QString& prefix, const QString& lang) const {
    QVariantList out;
    QString p = prefix.trimmed().toLower();
    if (p.isEmpty()) return QVariant(out);
    for (const Entry& e : entries()) {
        QString w = field(e, lang);
        bool hit = w.toLower().startsWith(p)
            || (lang != QStringLiteral("en") && romanOf(e, lang).startsWith(p));
        if (!hit) continue;
        out << QVariantMap{{QStringLiteral("word"), w},
            {QStringLiteral("gloss"), lang == QStringLiteral("en") ? e.hi : e.en},
            // gloss is Hindi for English input; roman below matches it
            {QStringLiteral("roman"), romanOf(e, lang == QStringLiteral("en")
                                                 ? QStringLiteral("hi") : lang)}};
        if (out.size() >= 8) break;
    }
    return QVariant(out);
}
QStringList TranslateBackend::phrasebook() const {
    return {QStringLiteral("Hello"), QStringLiteral("Thank you"),
            QStringLiteral("Good morning"), QStringLiteral("How are you"),
            QStringLiteral("Where is"), QStringLiteral("How much"),
            QStringLiteral("Please"), QStringLiteral("Help me"),
            QStringLiteral("I do not understand"), QStringLiteral("Good night")};
}
void TranslateBackend::recordHistory(const QString& source, const QString& target,
                                     const QString& from, const QString& to) {
    if (source.trimmed().isEmpty() || target.trimmed().isEmpty()) return;
    if (!m_history.isEmpty()) {
        QVariantMap top = m_history.first().toMap();
        if (top.value("source").toString() == source
            && top.value("from").toString() == from
            && top.value("to").toString() == to) return;
    }
    m_history.prepend(QVariantMap{{QStringLiteral("source"), source},
        {QStringLiteral("target"), target}, {QStringLiteral("from"), from},
        {QStringLiteral("to"), to}});
    while (m_history.size() > 50) m_history.removeLast();
    save(); emit changed();
}
void TranslateBackend::clearHistory() { m_history.clear(); save(); emit changed(); }
void TranslateBackend::removeHistory(int index) {
    if (index >= 0 && index < m_history.size()) {
        m_history.removeAt(index); save(); emit changed(); } }
bool TranslateBackend::toggleFavourite(const QString& source, const QString& target,
                                       const QString& from, const QString& to) {
    for (int i = 0; i < m_favourites.size(); ++i) {
        QVariantMap m = m_favourites[i].toMap();
        if (m.value("source").toString() == source
            && m.value("from").toString() == from
            && m.value("to").toString() == to) {
            m_favourites.removeAt(i); save(); emit changed(); return false;
        }
    }
    if (source.trimmed().isEmpty()) return false;
    m_favourites.prepend(QVariantMap{{QStringLiteral("source"), source},
        {QStringLiteral("target"), target}, {QStringLiteral("from"), from},
        {QStringLiteral("to"), to}});
    save(); emit changed(); return true;
}
void TranslateBackend::removeFavourite(int index) {
    if (index >= 0 && index < m_favourites.size()) {
        m_favourites.removeAt(index); save(); emit changed(); } }
bool TranslateBackend::copyText(const QString& text) {
    QClipboard* clip = QGuiApplication::clipboard();
    if (!clip) return false;
    clip->setText(text);
    return true;
}
QString TranslateBackend::clipboardText() const {
    QClipboard* clip = QGuiApplication::clipboard();
    return clip ? clip->text() : QString();
}
