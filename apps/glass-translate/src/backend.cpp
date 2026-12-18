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
