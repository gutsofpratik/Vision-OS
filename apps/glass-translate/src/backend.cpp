#include "backend.h"
#include "dictation.h"
#include "ocr.h"
#include "languages.h"
#include "speech.h"
#include "glasswallpaper.h"
#include <QClipboard>
#include <QMimeData>
#include <QDateTime>
#include <QDebug>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <functional>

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
it|यह|yah|हे|he
do|करना|karna|करणे|karne
not|नहीं|nahin|नाही|naahi
can|सकना|sakna|शकणे|shakne
will|होगा|hoga|होईल|hoeel
is|है|hai|आहे|aahe
am|हूँ|hoon|आहे|aahe
are|हैं|hain|आहेत|aahet
was|था|tha|होता|hota
were|थे|the|होते|hote
me|मुझे|mujhe|मला|malaa
us|हमें|hamein|आम्हाला|aamhaalaa
them|उन्हें|unhein|त्यांना|tyaannaa
him|उसे|use|त्याला|tyaalaa
her|उसे|use|तिला|tilaa
to|को|ko|ला|laa
in|में|mein|मध्ये|madhye
on|पर|par|वर|var
for|के लिए|ke liye|साठी|saathi
with|के साथ|ke saath|सोबत|sobat
from|से|se|पासून|paasoon
at|पर|par|वर|var
january|जनवरी|januari|जानेवारी|jaanevaari
february|फ़रवरी|farvari|फेब्रुवारी|februvaari
march|मार्च|maarch||
april|अप्रैल|aprail|एप्रिल|epril
may|मई|mai|मे|me
june|जून|joon||
july|जुलाई|julaai||
august|अगस्त|agast|ऑगस्ट|ogast
september|सितंबर|sitambar|सप्टेंबर|saptembar
october|अक्टूबर|aktoobar|ऑक्टोबर|oktobar
november|नवंबर|navambar|नोव्हेंबर|novhembar
december|दिसंबर|disambar|डिसेंबर|disembar
thirteen|तेरह|terah|तेरा|teraa
fourteen|चौदह|chaudah|चौदा|chaudaa
fifteen|पंद्रह|pandrah|पंधरा|pandhraa
sixteen|सोलह|solah|सोळा|solaa
seventeen|सत्रह|satrah|सतरा|satraa
eighteen|अठारह|athaarah|अठरा|athraa
nineteen|उन्नीस|unnees|एकोणीस|ekonis
sixty|साठ|saath||
seventy|सत्तर|sattar||
eighty|अस्सी|assi|ऐंशी|ainshi
ninety|नब्बे|nabbe|नव्वद|navvad
police|पुलिस|pulis|पोलीस|polees
ambulance|एम्बुलेंस|embulens|रुग्णवाहिका|rugnavahikaa
pharmacy|दवाखाना|davaakhaana|औषधालय|aushadhaalay
bank|बैंक|baink|बँक|bank
address|पता|pata|पत्ता|patta
message|संदेश|sandesh||
email|ईमेल|eemel||
internet|इंटरनेट|internet||
mobile|मोबाइल|mobail||
password|पासवर्ड|paasvard||
egg|अंडा|andaa|अंडं|anda
chicken|चिकन|chikan||
young|युवा|yuva|तरुण|tarun
ready|तैयार|taiyaar|तयार|tayaar
busy|व्यस्त|vyast||
alone|अकेला|akela|एकटा|ekta
together|साथ में|saath mein|एकत्र|ekatra
different|अलग|alag|वेगळा|vegla
bring|लाना|laana|आणणे|aanne
show|दिखाना|dikhaana|दाखवणे|daakhvne
ask|पूछना|poochhna|विचारणे|vichaarne
understand|समझना|samajhna|समजणे|samajne
remember|याद रखना|yaad rakhna|लक्षात ठेवणे|lakshaat thevne
forget|भूलना|bhoolna|विसरणे|visarne
bathroom|शौचालय|shauchaalay||
toilet|शौचालय|shauchaalay||
how far|कितनी दूर|kitni door|किती दूर|kiti door
go straight|सीधे जाइए|seedhe jaaiye|सरळ जा|saral jaa
turn left|बायाँ मुड़िए|baayaan mudiye|डावीकडे वळा|daavikade valaa
turn right|दायाँ मुड़िए|daayaan mudiye|उजवीकडे वळा|ujavikade valaa
where is the bathroom|शौचालय कहाँ है|shauchaalay kahaan hai|शौचालय कुठे आहे|shauchaalay kuthe aahe
i am lost|मैं खो गया हूँ|main kho gaya hoon|मी हरवलो आहे|mee harvalo aahe
call the police|पुलिस को बुलाइए|pulis ko bulaaiye|पोलीसांना बोलवा|poleesaannaa bolvaa
i need help|मुझे मदद चाहिए|mujhe madad chaahiye|मला मदत हवी आहे|malaa madat havi aahe
i am hungry|मुझे भूख लगी है|mujhe bhookh lagi hai|मला भूक लागली आहे|malaa bhook laagali aahe
i am thirsty|मुझे प्यास लगी है|mujhe pyaas lagi hai|मला तहान लागली आहे|malaa tahaan laagali aahe
how much does it cost|इसकी कीमत कितनी है|iski keemat kitni hai|याची किंमत किती आहे|yaachi kimmat kiti aahe
next week|अगले हफ़्ते|agle hafte|पुढच्या आठवड्यात|pudhchyaa aathavdyaat
last week|पिछले हफ़्ते|pichhle hafte|मागच्या आठवड्यात|maagchyaa aathavdyaat
what time is it|कितने बजे हैं|kitne baje hain|किती वाजले आहेत|kiti vaajle aahet
can you help me|क्या आप मेरी मदद कर सकते हैं|kya aap meri madad kar sakte hain|तुम्ही मला मदत करू शकता का|tumhi malaa madat karu shaktaa kaa
i do not speak hindi|मैं हिंदी नहीं बोलता|main hindi nahin bolta|मी हिंदी बोलत नाही|mee hindi bolat naahi
see you tomorrow|कल मिलेंगे|kal milenge|उद्या भेटू|udyaa bhetu
happy new year|नया साल मुबारक|naya saal mubaarak|नवीन वर्षाच्या शुभेच्छा|naveen varshaachya shubhechha
best wishes|शुभकामनाएँ|shubhkaamnayen|शुभेच्छा|shubhechha
i want water|मुझे पानी चाहिए|mujhe paani chaahiye|मला पाणी हवं आहे|malaa paani hava aahe
where are you|आप कहाँ हैं|aap kahaan hain|तुम्ही कुठे आहात|tumhi kuthe aahaat
i am here|मैं यहाँ हूँ|main yahaan hoon|मी इथे आहे|mee ithe aahe
come here|यहाँ आइए|yahaan aaiye|इथे या|ithe yaa
wait a minute|एक मिनट रुकिए|ek minat rukiye|एक मिनिट थांबा|ek minit thaambaa
no problem|कोई बात नहीं|koi baat nahin|काही हरकत नाही|kaahi harkat naahi
of course|बिल्कुल|bilkul|नक्की|nakki
maybe|शायद|shaayad|कदाचित|kadaachit
quickly|जल्दी से|jaldi se|लवकर|lavkar
carefully|ध्यान से|dhyaan se|काळजीपूर्वक|kaaljipoorvak
classroom|कक्षा|kaksha|वर्ग|varga
exam|परीक्षा|pareeksha||
homework|गृहकार्य|gruhakaarya|गृहपाठ|gruhapaath
lesson|पाठ|paath|धडा|dhadaa
library|पुस्तकालय|pustakaalay|ग्रंथालय|granthaalay
notebook|नोटबुक|notebook|वही|vahee
pencil|पेंसिल|pensil|पेन्सिल|pensil
desk|मेज़|mez|टेबल|tebal
chair|कुर्सी|kursee|खुर्ची|khurchee
office|कार्यालय|kaaryaalay||
meeting|बैठक|baithak||
project|परियोजना|pariyojanaa|प्रकल्प|prakalp
report|रिपोर्ट|report|अहवाल|ahavaal
file|फ़ाइल|faail|फाइल|faail
letter|पत्र|patra||
signature|हस्ताक्षर|hastaakshar|स्वाक्षरी|svaaksharee
fever|बुख़ार|bukhaar|ताप|taap
cough|खाँसी|khaanssee|खोकला|khokalaa
common cold|जुकाम|jukaam|सर्दी|sardee
headache|सिरदर्द|sirdard|डोकेदुखी|dokedukhee
stomach|पेट|pet|पोट|pot
blood|खून|khoon|रक्त|rakta
nurse|नर्स|nars|परिचारिका|parichaarikaa
clinic|क्लिनिक|klinik|दवाखाना|davaakhaanaa
rest|आराम|aaraam|विश्रांती|vishraantee
exercise|व्यायाम|vyaayaam||
i have a fever|मुझे बुख़ार है|mujhe bukhaar hai|मला ताप आहे|malaa taap aahe
i need a doctor|मुझे डॉक्टर चाहिए|mujhe doctor chaahiye|मला डॉक्टर हवा आहे|malaa doctor havaa aahe
luggage|सामान|saamaan||
passport|पासपोर्ट|paasport||
visa|वीज़ा|veezaa|व्हिसा|vhisaa
journey|यात्रा|yaatraa|प्रवास|pravaas
platform|प्लेटफ़ॉर्म|pletform|फलाट|phalaat
seat|सीट|seet|जागा|jaagaa
window seat|खिड़की वाली सीट|khidki waali seet|खिडकीजवळची जागा|khidkijavalchee jaagaa
departure|प्रस्थान|prasthaan||
arrival|आगमन|aagaman||
bridge|पुल|pul|पूल|pool
traffic|यातायात|yaataayaat|वाहतूक|vaahatuk
bicycle|साइकिल|saaikil|सायकल|saaykal
motorcycle|मोटरसाइकिल|motarsaaikil|दुचाकी|duchaakee
driver|चालक|chaalak||
passenger|यात्री|yaatree|प्रवासी|pravaasee
stop here|यहाँ रोकिए|yahaan rokiye|इथे थांबा|ithe thaambaa
slow down|धीरे चलाइए|dheere chalaaiye|हळू चालवा|halu chaalvaa
potato|आलू|aaloo|बटाटा|bataataa
tomato|टमाटर|tamaatar|टोमॅटो|tomato
onion|प्याज़|pyaaz|कांदा|kaandaa
garlic|लहसुन|lahsun|लसूण|lasoon
ginger|अदरक|adrak|आले|aale
spicy|मसालेदार|masaaledaar|तिखट|tikhat
sweet|मीठा|meethaa|गोड|god
sour|खट्टा|khattaa|आंबट|aambat
bitter|कड़वा|kadvaa|कडू|kadoo
menu|मेनू|menu||
bill|बिल|bil||
bill please|बिल दीजिए|bil deejiye|बिल द्या|bil dyaa
no sugar|चीनी नहीं|cheeni nahin|साखर नको|saakhar nako
delicious|स्वादिष्ट|svaadisht|चविष्ट|chavishta
kitchen|रसोई|rasoee|स्वयंपाकघर|svayampaakghar
bedroom|शयनकक्ष|shayankaksh|झोपायची खोली|jhopaaychee kholi
garden|बगीचा|bageechaa|बाग|baag
lock|ताला|taalaa|कुलूप|kuloop
soap|साबुन|saabun||
towel|तौलिया|tauliyaa|टॉवेल|tovel
mirror|आईना|aainaa|आरसा|aarsaa
clock|घड़ी|ghadee|घड्याळ|ghadyaal
battery|बैटरी|baitree|बॅटरी|batree
charger|चार्जर|chaarjar||
wifi|वाई-फ़ाई|waai-faai||
screen|स्क्रीन|skreen|पडदा|padadaa
keyboard|कीबोर्ड|keebord||
mouse|माउस|maaus||
printer|प्रिंटर|printar||
camera|कैमरा|kaimraa||
photo|फ़ोटो|foto|फोटो|foto
video|वीडियो|veediyo|व्हिडिओ|vhidio
phone call|फ़ोन कॉल|phone kaal|फोन कॉल|phone kaal
website|वेबसाइट|websaait||
app|ऐप|aip|अॅप|ap
settings|सेटिंग|seting|सेटिंग्ज|setingj
download|डाउनलोड|daaunlod||
upload|अपलोड|aplod||
search|खोज|khoj|शोध|shodh
user|उपयोगकर्ता|upyogkartaa|वापरकर्ता|vaaparkartaa
cloud|बादल|baadal|ढग|dhag
snow|बर्फ़|barf||
storm|तूफ़ान|toofaan|वादळ|vaadal
lightning|बिजली|bijlee|वीज|veej
thunder|गरज|garaj||
forest|जंगल|jangal|वन|van
lake|झील|jheel|तलाव|talaav
island|द्वीप|dveep|बेट|bet
beach|समुद्र तट|samudra tat|समुद्रकिनारा|samudrakinaaraa
sand|रेत|ret|वाळू|vaaloo
stone|पत्थर|patthar|दगड|dagad
gold|सोना|sonaa||
silver|चाँदी|chaandee||
farmer|किसान|kisaan|शेतकरी|shetkaree
shopkeeper|दुकानदार|dukaandaar||
engineer|इंजीनियर|injiniyar|अभियंता|abhiyantaa
artist|कलाकार|kalaakaar||
singer|गायक|gaayak||
writer|लेखक|lekhak||
guard|पहरेदार|paharedaar|रक्षक|rakshak
neighbour|पड़ोसी|padosi|शेजारी|shejaaree
guest|मेहमान|mehmaan|पाहुणा|paahunaa
baby|शिशु|shishu|बाळ|baal
close|बंद करना|band karnaa|बंद करणे|band karne
open the door|दरवाज़ा खोलिए|darvaaza kholiye|दार उघडा|daar ughdaa
close the door|दरवाज़ा बंद कीजिए|darvaaza band keejiye|दार बंद करा|daar band karaa
cook|खाना बनाना|khaanaa banaanaa|स्वयंपाक करणे|svayampaak karne
wash|धोना|dhonaa|धुणे|dhune
clean the room|कमरा साफ़ कीजिए|kamraa saaf keejiye|खोली स्वच्छ करा|kholi svachha karaa
drive|चलाना|chalaanaa|चालवणे|chaalavne
fly|उड़ना|udnaa|उडणे|udne
swim|तैरना|tairnaa|पोहणे|pohne
dance|नाचना|naachnaa|नाचणे|naachne
sing|गाना|gaanaa|गाणे|gaane
laugh|हँसना|hansnaa|हसणे|hasne
cry|रोना|ronaa|रडणे|radne
smile|मुस्कुराना|muskuraanaa|स्मित करणे|smit karne
empty|खाली|khaalee|रिकामा|rikaamaa
full|भरा|bharaa|भरलेला|bharlelaa
heavy|भारी|bhaaree|जड|jad
light|हल्का|halkaa|हलका|halkaa
bright|चमकदार|chamakdaar|तेजस्वी|tejasvee
dark|अंधेरा|andheraa|अंधार|andhaar
quiet|शांत|shaant||
loud|ज़ोरदार|zordaar|मोठा आवाज|mothaa aavaaj
safe|सुरक्षित|surakshit||
dangerous|ख़तरनाक|khatarnaak|धोकादायक|dhokaadaayak
sick|बीमार|beemaar|आजारी|aajaaree
healthy|स्वस्थ|svasth|निरोगी|nirogee
i am a student|मैं छात्र हूँ|main chhaatra hoon|मी विद्यार्थी आहे|mee vidyaarthi aahe
where do you live|आप कहाँ रहते हैं|aap kahaan rahte hain|तुम्ही कुठे राहता|tumhi kuthe raahataa
i live in india|मैं भारत में रहता हूँ|main bhaarat mein rahtaa hoon|मी भारतात राहतो|mee bhaaraataat raahato
do you speak english|क्या आप अंग्रेज़ी बोलते हैं|kya aap angrezi bolte hain|तुम्ही इंग्रजी बोलता का|tumhi ingraji boltaa kaa
please repeat|कृपया फिर से कहिए|kripaya phir se kahiye|कृपया पुन्हा सांगा|kripaya punhaa saangaa
write it down|लिख दीजिए|likh deejiye|लिहून द्या|lihoon dyaa
how long|कितनी देर|kitnee der|किती वेळ|kiti vel
one moment|एक क्षण|ek kshan||
i will come tomorrow|मैं कल आऊँगा|main kal aaoongaa|मी उद्या येईन|mee udyaa yeein
call me|मुझे कॉल कीजिए|mujhe kaal keejiye|मला कॉल करा|malaa kaal karaa
send a message|संदेश भेजिए|sandesh bhejiye|संदेश पाठवा|sandesh paathvaa
what happened|क्या हुआ|kya huaa|काय झालं|kaay jhaala
are you okay|क्या आप ठीक हैं|kya aap theek hain|तुम्ही ठीक आहात का|tumhi theek aahaat kaa
i am sick|मैं बीमार हूँ|main beemaar hoon|मी आजारी आहे|mee aajaaree aahe
take this medicine|यह दवा लीजिए|yah davaa leejiye|हे औषध घ्या|he aushadh ghyaa
drink water|पानी पीजिए|paani peejiye|पाणी प्या|paani pyaa
sit here|यहाँ बैठिए|yahaan baithiye|इथे बसा|ithe basaa
stand up|खड़े हो जाइए|khade ho jaaiye|उभे राहा|ubhe raahaa
come with me|मेरे साथ आइए|mere saath aaiye|माझ्यासोबत या|maajhyaasobat yaa
happy journey|यात्रा मंगलमय हो|yaatraa mangalmay ho|प्रवास सुखाचा हो|pravaas sukhaachaa ho
rupee|रुपया|rupayaa||
dollar|डॉलर|daalar||
euro|यूरो|yooro||
pound|पाउंड|paaund||
percent|प्रतिशत|pratishat|टक्के|takke
kilogram|किलोग्राम|kilograam||
kilometre|किलोमीटर|kilomeetar||
litre|लीटर|leetar||
had|था|thaa|होता|hotaa
has|है|hai|आहे|aahe
have|है|hai|आहे|aahe
did|किया|kiyaa|केले|kele
does|करता है|karta hai|करतो|karto
could|सकता था|sakta thaa|शकत होता|shakat hotaa
should|चाहिए|chaahiye|पाहिजे|paahije
would|होता|hotaa|असता|asataa
must|ज़रूर चाहिए|zaroor chaahiye|नक्की पाहिजे|nakki paahije
let|देना|denaa|देणे|dene
kind|दयालु|dayaalu|दयाळू|dayaalu
care|देखभाल|dekhbhaal|काळजी|kaaljee
use|उपयोग|upyog|वापर|vaapar
purple|बैंगनी|bainganee|जांभळा|jaambhalaa
grey|धूसर|dhoosar|राखाडी|raakhaadee
gray|धूसर|dhoosar|राखाडी|raakhaadee
goat|बकरी|bakree|शेळी|shelee
sheep|भेड़|bhed|मेंढी|mendhee
oil|तेल|tel||
king|राजा|raajaa||
queen|रानी|raanee|राणी|raanee
town|कस्बा|kasbaa|नगर|nagar
table|मेज़|mez|टेबल|tebal
bed|बिस्तर|bistar|पलंग|palang
star|तारा|taaraa||
angry|गुस्सा|gussaa|रागावलेला|raagaavlelaa
straight|सीधा|seedhaa|सरळ|saral
before|पहले|pahle|आधी|aadhee
after|बाद में|baad mein|नंतर|nantar
often|अक्सर|aksar|बऱ्याचदा|baryaachadaa
few|कुछ|kuchh|काही|kaahee
last|आखिरी|aakhiree|शेवटचा|shevatchaa
next|अगला|aglaa|पुढचा|pudhchaa
another|दूसरा|doosraa|दुसरा|dusraa
each|हर|har|प्रत्येक|pratyek
delhi|दिल्ली|dillee||
mumbai|मुंबई|mumbaee||
nature|प्रकृति|prakriti|निसर्ग|nisarga
minus|ऋण|rin|वजा|vajaa
paise|पैसे|paise||
bottle|बोतल|botal|बाटली|baatlee
cup|कप|kap||
plate|थाली|thaalee|ताट|taat
spoon|चम्मच|chammach|चमचा|chamchaa
knife|चाकू|chaakoo|सुरी|suree
fork|काँटा|kaantaa||
toothbrush|टूथब्रश|toothbrush||
watch|घड़ी|ghadee||
calendar|कैलेंडर|kailendar|दिनदर्शिका|dindarshikaa
gift|उपहार|uphaar|भेट|bhet
toy|खिलौना|khilaunaa|खेळणे|khelne
ball|गेंद|gend|चेंडू|chendoo
game|खेल|khel|खेळ|khel
poem|कविता|kavitaa||
news|समाचार|samaachaar|बातमी|baatamee
idea|विचार|vichaar|कल्पना|kalpanaa
problem|समस्या|samasyaa|अडचण|adchan
example|उदाहरण|udaaharan||
sentence|वाक्य|vaakya||
page|पृष्ठ|prishth|पान|paan
chapter|अध्याय|adhyaay|प्रकरण|prakaran
class|कक्षा|kakshaa|वर्ग|varga
result|परिणाम|parinaam|निकाल|nikaal
job|नौकरी|naukree|नोकरी|nokree
rich|अमीर|ameer|श्रीमंत|shreemant
poor|गरीब|gareeb||
soft|नरम|naram|मऊ|mau
hard|कठिन|kathin|कठीण|katheen
ugly|बदसूरत|badsoorat|कुरूप|kuroop
long|लंबा|lambaa|लांब|laamb
short|छोटा|chhotaa|लहान|lahan
high|ऊँचा|oonchaa|उंच|uncha
low|नीचा|neechaa|खालचा|khaalchaa
deep|गहरा|gahraa|खोल|khol
wide|चौड़ा|chauda|रुंद|rund
narrow|संकरा|sankaraa|अरुंद|arund
thick|मोटा|motaa|जाड|jaad
thin|पतला|patlaa|बारीक|baareek
cool|ठंडा|thandaa|थंड|thand
dry|सूखा|sookhaa|कोरडा|koradaa
wet|गीला|geelaa|ओला|olaa
above|ऊपर|oopar|वर|var
below|नीचे|neeche|खाली|khaalee
between|बीच में|beech mein|मध्ये|madhye
already|पहले ही|pahle hee|आधीच|aadheech
still|अभी भी|abhee bhee|अजूनही|ajunhee
again|फिर|phir|पुन्हा|punhaa
really|सच में|sach mein|खरोखर|kharokhar
just|बस|bas|फक्त|fakta
only|केवल|keval|फक्त|fakta
even|भी|bhee|सुद्धा|suddhaa
almost|लगभग|lagbhag|जवळपास|javlapaas
quite|काफी|kaafee|बरेच|barech
too|भी|bhee|सुद्धा|suddhaa
enough|काफी|kaafee|पुरेसे|purese
most|सबसे ज़्यादा|sabse zyaadaa|सर्वात जास्त|sarvaat jaast
least|सबसे कम|sabse kam|सर्वात कमी|sarvaat kamee
none|कोई नहीं|koi nahin|कोणीही नाही|koneehee naahee
both|दोनों|donon|दोन्ही|donhee
either|या तो|yaa to|एकतर|ektar
own|अपना|apnaa|स्वतःचा|swatachaa
such|ऐसा|aisaa|असा|asaa
whom|किसे|kise|कोणाला|konaalaa
whose|किसका|kiskaa|कोणाचा|konaachaa
open the window|खिड़की खोलिए|khidkee kholiye|खिडकी उघडा|khidkee ughdaa
close the window|खिड़की बंद कीजिए|khidkee band keejiye|खिडकी बंद करा|khidkee band karaa
turn on the light|बत्ती जलाइए|battee jalaaiye|दिवा लावा|divaa laavaa
turn off the light|बत्ती बुझाइए|battee bujhaaiye|दिवा बंद करा|divaa band karaa
where is the key|चाबी कहाँ है|chaabi kahaan hai|किल्ली कुठे आहे|killee kuthe aahe
i am at home|मैं घर पर हूँ|main ghar par hoon|मी घरी आहे|mee gharee aahe
good work|अच्छा काम|achha kaam|चांगले काम|chaangle kaam
well done|शाबाश|shaabaash|छान|chhaan
i am busy|मैं व्यस्त हूँ|main vyast hoon|मी व्यस्त आहे|mee vyast aahe
please wait|कृपया प्रतीक्षा कीजिए|kripaya prateeksha keejiye|कृपया थांबा|kripaya thaambaa
one minute please|एक मिनट कृपया|ek minat kripaya|एक मिनिट कृपया|ek minit kripaya
get well soon|जल्द ठीक हो जाइए|jald theek ho jaaiye|लवकर बरे व्हा|lavkar bare vhaa
i agree|मैं सहमत हूँ|main sahmat hoon|मी सहमत आहे|mee sahmat aahe
i do not agree|मैं सहमत नहीं हूँ|main sahmat nahin hoon|मी सहमत नाही|mee sahmat naahee
be careful|सावधान रहिए|saavdhaan rahiye|काळजी घ्या|kaaljee ghyaa
hurry up|जल्दी कीजिए|jaldee keejiye|लवकर करा|lavkar karaa
go there|वहाँ जाइए|vahaan jaaiye|तिकडे जा|tikde jaa
sit down|बैठ जाइए|baith jaaiye|बसा|basaa
stand here|यहाँ खड़े रहिए|yahaan khade rahiye|इथे उभे राहा|ithe ubhe raahaa
mine|मेरा|mera|माझा|maazaa
yours|तुम्हारा|tumhaara|तुझा|tujhaa
his|उसका|uska|त्याचा|tyaachaa
hers|उसकी|uski|तिचा|tichaa
ours|हमारा|hamaara|आमचा|aamchaa
theirs|उनका|unka|त्यांचा|tyaanchaa
nothing|कुछ नहीं|kuchh nahin|काही नाही|kaahi naahi
nobody|कोई नहीं|koi nahin|कोणी नाही|koni naahi
nowhere|कहीं नहीं|kaheen nahin|कुठेही नाही|kuthehi naahi
do not worry|चिंता मत करो|chinta mat karo|काळजी करू नका|kaalji karu nakaa
what is this|यह क्या है|yah kya hai|हे काय आहे|he kaay aahe
who is that|वह कौन है|vah kaun hai|तो कोण आहे|to kon aahe
when will you come|तुम कब आओगे|tum kab aaoge|तू कधी येशील|tu kadhi yesheel
why not|क्यों नहीं|kyon nahin|का नाही|kaa naahi
how do you say|कैसे कहते हैं|kaise kehte hain|कसं म्हणतात|kasa mhantaat
which one|कौन सा|kaun sa|कोणता|kontaa
whose is this|यह किसका है|yah kiska hai|हे कोणाचं आहे|he konaacha aahe
how old are you|आपकी उम्र क्या है|aapki umr kya hai|तुमचं वय काय आहे|tumcha vay kaay aahe
dawn|भोर|bhor|पहाट|pahaat
noon|दोपहर|dopahar|दुपार|dupaar
midnight|आधी रात|aadhi raat|मध्यरात्र|madhyaraatra
tonight|आज रात|aaj raat|आज रात्री|aaj raatri
this morning|आज सुबह|aaj subah|आज सकाळी|aaj sakaali
this evening|आज शाम|aaj shaam|आज संध्याकाळी|aaj sandhyakaali
last night|कल रात|kal raat|काल रात्री|kaal raatri
next month|अगले महीने|agle mahine|पुढच्या महिन्यात|pudhchya mahinyaat
last year|पिछले साल|pichhle saal|गेल्या वर्षी|gelyaa varshee
every day|हर दिन|har din|रोज|roj
weekend|सप्ताहांत|saptahaant|आठवड्याचा शेवट|aathvadyaachaa shevat
it is raining|बारिश हो रही है|baarish ho rahi hai|पाऊस पडत आहे|paaus padat aahe
it is hot|गर्मी है|garmi hai|गरम आहे|garam aahe
it is cold|ठंड है|thand hai|थंड आहे|thand aahe
cloudy|बादल छाए हैं|baadal chhaaye hain|ढगाळ आहे|dhagaal aahe
sunny|धूप है|dhoop hai|ऊन आहे|oon aahe
windy|हवा तेज़ है|hava tez hai|वारा जोरात आहे|vaaraa joraat aahe
foggy|कोहरा है|kohra hai|धुकं आहे|dhuka aahe
umbrella|छाता|chhaata|छत्री|chhatri
season|मौसम|mausam|हवामान|havaamaan
temperature|तापमान|taapmaan||
humidity|नमी|nami|आर्द्रता|aardrataa
flood|बाढ़|baadh|पूर|poor
drought|सूखा|sookha|दुष्काळ|dushkaal
nose|नाक|naak||
ear|कान|kaan||
mouth|मुँह|munh|तोंड|tond
hair|बाल|baal|केस|kes
leg|टाँग|taang|पाय|paay
foot|पैर|pair|पाय|paay
arm|बाँह|baanh|हात|haat
finger|उँगली|ungli|बोट|bot
neck|गर्दन|gardan|मान|maan
shoulder|कंधा|kandha|खांदा|khaandaa
knee|घुटना|ghutna|गुडघा|gudghaa
chest|छाती|chhaati||
tooth|दाँत|daant||
tongue|जीभ|jeebh||
skin|त्वचा|tvacha||
bone|हड्डी|haddi|हाड|haad
back|पीठ|peeth|पाठ|paath
face|चेहरा|chehra|चेहरा|chehraa
lip|होंठ|honth|ओठ|oth
cheek|गाल|gaal||
forehead|माथा|maatha|कपाळ|kapaal
circle|वृत्त|vritt|वर्तुळ|vartul
square|वर्ग|varg|चौकोन|chaukon
triangle|त्रिकोण|trikon|त्रिकोण|trikon
rectangle|आयत|aayat||
line|रेखा|rekha|रेषा|reshaa
shape|आकार|aakaar||
round|गोल|gol||
golden|सुनहरा|sunehra|सोनेरी|soneri
light blue|हल्का नीला|halka neela|फिकट निळा|phikat nilaa
dark green|गहरा हरा|gehra hara|गडद हिरवा|gadad hiravaa
cent|सेंट|sent||
yen|येन|yen||
cash|नकद|nakad|रोख|rokh
coin|सिक्का|sikka|नाणं|naana
banknote|नोट|not||
change money|छुट्टे|chhutte|सुट्टे|sutte
discount|छूट|chhoot|सूट|soot
free of charge|मुफ़्त|muft|मोफत|mophat
salary|वेतन|vetan|पगार|pagaar
tax|कर|kar||
loan|कर्ज़|karz|कर्ज|karj
account|खाता|khaata|खातं|khaata
call a doctor|डॉक्टर को बुलाइए|doctor ko bulaaiye|डॉक्टरला बोलवा|doctorlaa bolvaa
i need water|मुझे पानी चाहिए|mujhe paani chaahiye|मला पाणी हवं आहे|malaa paani hava aahe
where is the hospital|अस्पताल कहाँ है|aspataal kahaan hai|रुग्णालय कुठे आहे|rugnaalaya kuthe aahe
i am allergic|मुझे एलर्जी है|mujhe allergy hai|मला ऍलर्जी आहे|malaa allergy aahe
danger|खतरा|khatra|धोका|dhokaa
exit|निकास|nikaas|बाहेरचा रस्ता|baaherchaa rastaa
entrance|प्रवेश|pravesh||
floor|मंज़िल|manzil|मजला|majlaa
stairs|सीढ़ियाँ|seedhiyaan|जिना|jinaa
lift|लिफ्ट|lift||
reservation|आरक्षण|aarakshan||
one way|एक तरफ़ा|ek tarfa|एकेरी|ekeri
return ticket|वापसी टिकट|vaapsi ticket|परतीचं तिकीट|particha tikit
begin|शुरू करना|shuru karna|सुरू करणे|suru karne
arrive|पहुँचना|pahunchna|पोहोचणे|pohochne
leave|छोड़ना|chhodna|सोडणे|sodne
return|लौटना|lautna|परतणे|paratne
meet|मिलना|milna|भेटणे|bhetne
call|बुलाना|bulaana|बोलावणे|bolaavne
send|भेजना|bhejna|पाठवणे|paathavne
receive|पाना|paana|मिळणे|milne
pay|भुगतान करना|bhugtaan karna|पैसे देणे|paise dene
choose|चुनना|chunna|निवडणे|nivadne
try|कोशिश करना|koshish karna|प्रयत्न करणे|prayatna karne
happen|होना|hona|होणे|hone
become|बनना|banna|होणे|hone
make|बनाना|banaana|बनवणे|banavne
say|कहना|kehna|म्हणणे|mhanne
feel|महसूस करना|mehsoos karna|वाटणे|vaatne
uncle|चाचा|chaacha|काका|kaakaa
aunt|बुआ|bua|आत्या|aatyaa
grandfather|दादा|daada|आजोबा|aajobaa
grandmother|दादी|daadi|आजी|aaji
festival|त्योहार|tyohaar|सण|san
holiday|छुट्टी|chhutti|सुट्टी|sutti
wedding|शादी|shaadi|लग्न|lagna
birthday|जन्मदिन|janmadin|वाढदिवस|vaadhdivas
nephew|भतीजा|bhatija|पुतण्या|putanya
niece|भतीजी|bhatiji|पुतणी|putani
elder brother|बड़ा भाई|bada bhaai|मोठा भाऊ|mothaa bhaau
elder sister|बड़ी बहन|badi bahan|मोठी बहीण|mothi baheen
younger brother|छोटा भाई|chhota bhaai|लहान भाऊ|lahaan bhaau
younger sister|छोटी बहन|chhoti bahan|लहान बहीण|lahaan baheen
parents|माता-पिता|maata-pita|आई-वडील|aai-vadeel
grandparents|दादा-दादी|daada-daadi|आजी-आजोबा|aaji-aajobaa
relatives|रिश्तेदार|rishtedaar|नातेवाईक|naatevaaik
twins|जुड़वाँ|judvaan|जुळी|juli
elbow|कोहनी|kohni|कोपर|kopar
thumb|अँगूठा|angootha|अंगठा|angthaa
ankle|टखना|takhna|घोटा|ghotaa
wrist|कलाई|kalaai|मनगट|mangat
waist|कमर|kamar|कंबर|kambar
brain|दिमाग|dimaag|मेंदू|mendu
injury|चोट|chot|जखम|jakham
bandage|पट्टी|patti||
injection|इंजेक्शन|injection||
operation|ऑपरेशन|operation|शस्त्रक्रिया|shastrakriyaa
patient|मरीज़|mareez|रुग्ण|rugna
disease|बीमारी|beemaari|आजार|aajaar
treatment|इलाज|ilaaj|उपचार|upchaar
it hurts|दर्द हो रहा है|dard ho raha hai|दुखत आहे|dukhat aahe
i have a headache|मुझे सिरदर्द है|mujhe sirdard hai|मला डोकेदुखी आहे|malaa dokedukhee aahe
i have a stomach ache|मुझे पेट दर्द है|mujhe pet dard hai|मला पोटदुखी आहे|malaa potdukhee aahe
call an ambulance|एम्बुलेंस बुलाइए|ambulance bulaaiye|रुग्णवाहिका बोलवा|rugnavaahikaa bolvaa
i need an ambulance|मुझे एम्बुलेंस चाहिए|mujhe ambulance chaahiye|मला रुग्णवाहिका हवी आहे|malaa rugnavaahikaa havi aahe
auto rickshaw|ऑटो रिक्शा|auto rickshaw|ऑटो रिक्षा|auto rikshaa
metro|मेट्रो|metro||
flight|उड़ान|udaan|उड्डाण|uddaan
petrol|पेट्रोल|petrol||
diesel|डीज़ल|deezal|डिझेल|dijhel
horn|हॉर्न|horn||
brake|ब्रेक|brake||
helmet|हेलमेट|helmet|हेल्मेट|helmet
fare|किराया|kiraaya|भाडे|bhaade
how much is the fare|किराया कितना है|kiraaya kitna hai|भाडे किती आहे|bhaade kiti aahe
stop the bus|बस रोकिए|bus rokiye|बस थांबवा|bus thaambvaa
is this seat free|क्या यह सीट खाली है|kya yah seat khaali hai|ही जागा रिकामी आहे का|hee jaagaa rikaami aahe kaa
i want to go|मुझे जाना है|mujhe jaana hai|मला जायचं आहे|malaa jaaycha aahe
where are you going|आप कहाँ जा रहे हैं|aap kahaan ja rahe hain|तुम्ही कुठे जात आहात|tumhi kuthe jaat aahaat
too expensive|बहुत महँगा है|bahut mahanga hai|खूप महाग आहे|khoop mahaag aahe
please reduce the price|दाम कम कीजिए|daam kam keejiye|किंमत कमी करा|kimmat kami karaa
show me another|दूसरा दिखाइए|doosra dikhaaiye|दुसरं दाखवा|dusara daakhvaa
i want to buy|मुझे खरीदना है|mujhe khareedna hai|मला विकत घ्यायचं आहे|malaa vikat ghyaaycha aahe
size|आकार|aakaar||
colour|रंग|rang||
color|रंग|rang||
customer|ग्राहक|graahak||
receipt|रसीद|raseed|पावती|paavati
do you have change|क्या आपके पास छुट्टे हैं|kya aapke paas chhutte hain|तुमच्याकडे सुट्टे आहेत का|tumchyaakade sutte aahet kaa
pence|पेंस|pens|पेन्स|pens
principal|प्राचार्य|praachaarya||
subject|विषय|vishay||
marks|अंक|ank|गुण|gun
attendance|हाज़िरी|haaziri|हजेरी|hajeri
manager|प्रबंधक|prabandhak|व्यवस्थापक|vyavasthaapak
employee|कर्मचारी|karmachaari||
interview|साक्षात्कार|saakshaatkaar|मुलाखत|mulaakhat
i have a question|मेरा एक प्रश्न है|mera ek prashn hai|मला एक प्रश्न आहे|malaa ek prashna aahe
please explain|कृपया समझाइए|kripaya samjhaaiye|कृपया समजावून सांगा|kripaya samjaavoon saangaa
i know|मुझे पता है|mujhe pata hai|मला माहीत आहे|malaa maahit aahe
i do not know|मुझे नहीं पता|mujhe nahin pata|मला माहीत नाही|malaa maahit naahi
push|धकेलना|dhakelna|ढकलणे|dhakalne
pull|खींचना|kheenchna|ओढणे|odhne
carry|उठाना|uthaana|उचलणे|uchalne
throw|फेंकना|phenkna|फेकणे|fekne
catch|पकड़ना|pakadna|पकडणे|pakadne
cut|काटना|kaatna|कापणे|kaapne
break|तोड़ना|todna|तोडणे|todne
wear|पहनना|pahanna|घालणे|ghaalne
hate|नफ़रत करना|nafrat karna|तिटकारा करणे|titkaaraa karne
desert|रेगिस्तान|registaan|वाळवंट|vaalvant
valley|घाटी|ghaati|दरी|dari
field|खेत|khet|शेत|shet
park|पार्क|park|बाग|baag
temple|मंदिर|mandir||
mosque|मस्जिद|masjid|मशीद|masheed
church|गिरजाघर|girjaaghar|चर्च|charch
post office|डाकघर|daakghar|टपाल कार्यालय|tapaal kaaryaalay
police station|पुलिस थाना|police thaana|पोलीस ठाणे|polees thaane
tiger|बाघ|baagh|वाघ|vaagh
lion|शेर|sher|सिंह|sinha
monkey|बंदर|bandar|माकड|maakad
snake|साँप|saanp|साप|saap
north|उत्तर|uttar||
south|दक्षिण|dakshin||
east|पूर्व|poorv||
west|पश्चिम|pashchim||
dal|दाल|daal|डाळ|daal
roti|रोटी|roti|चपाती|chapaati
soup|सूप|soup||
salad|सलाद|salaad|कोशिंबीर|koshimbir
lemon|नींबू|neembu|लिंबू|limbu
grape|अंगूर|angoor|द्राक्ष|draaksha
watermelon|तरबूज़|tarbooz|कलिंगड|kalingad
coconut|नारियल|naariyal|नारळ|naaral
chilli|मिर्च|mirch|मिरची|mirchi
turmeric|हल्दी|haldi|हळद|halad
ghee|घी|ghee|तूप|toop
curd|दही|dahi||
butter|मक्खन|makkhan|लोणी|loni
brave|बहादुर|bahaadur|शूर|shoor
clever|चालाक|chaalaak|हुशार|hushaar
smart|होशियार|hoshiyaar|हुशार|hushaar
honest|ईमानदार|eemaandaar|प्रामाणिक|praamanik
polite|विनम्र|vinamr|नम्र|namra
rude|असभ्य|asabhya|उद्धट|uddhat
large|बड़ा|bada|मोठा|mothaa
quick|तेज़|tez|जलद|jalad
glad|खुश|khush|आनंदी|aanandi
street|सड़क|sadak|रस्ता|rastaa
store|दुकान|dukaan||
talk|बात करना|baat karna|बोलणे|bolne
end|अंत|ant|शेवट|shevat
ill|बीमार|beemaar|आजारी|aajaaree
cost|कीमत|keemat|किंमत|kimmat
half an hour|आधा घंटा|aadha ghanta|अर्धा तास|ardhaa taas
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
// Devanagari spelling variants that mean the same word: nukta
// (क़िताब typed for किताब), anusvara vs explicit nasal (हिन्दी for
// हिंदी), chandrabindu, and zero-width joiners from IMEs. Lookup
// tries the typed form first, then these folds; the stored form
// is what gets shown back, never the folded one.
QString foldDevanagari(QString text) {
    text = text.normalized(QString::NormalizationForm_D);
    QString out;
    for (QChar c : text) {
        const ushort u = c.unicode();
        if (u == 0x200C || u == 0x200D) continue; // ZWNJ/ZWJ
        if (u == 0x093C) continue; // nukta
        if (u == 0x0901 || u == 0x0902) continue; // chandrabindu/anusvara
        if (u == 0x094D && !out.isEmpty()
            && (out.back().unicode() == 0x0928
                || out.back().unicode() == 0x092E)) {
            out.chop(1); // हिन्दी -> हिदी, matching हिंदी folded
            continue;
        }
        out += c;
    }
    return out.normalized(QString::NormalizationForm_C);
}
// Exact key first, then the Devanagari fold of the key against
// folded index keys (indexFor stores both). -1 when absent.
int lookupFolded(const QHash<QString, int>& idx,
                 const QString& key) {
    auto it = idx.constFind(key);
    if (it != idx.constEnd()) return it.value();
    const QString folded = foldDevanagari(key);
    if (folded == key) return -1;
    it = idx.constFind(QStringLiteral("\x01") + folded);
    return it == idx.constEnd() ? -1 : it.value();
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
            const QString folded =
                QStringLiteral("\x01") + foldDevanagari(key);
            if (!m.contains(folded)) m.insert(folded, i);
        }
        if (lang != QStringLiteral("en")) {
            QString r = romanOf(list[i], lang).toLower();
            if (!r.isEmpty() && !m.contains(r)) m.insert(r, i);
        }
    }
    // Common romanised spelling variants people actually type
    // (dhanyavad for dhanyavaad, shukriya for thank you). They
    // resolve to the real entry; the stored romanisation shown
    // back is always the dictionary's own.
    if (lang != QStringLiteral("en")) {
        static const QHash<QString, QString> alias = {
            {QStringLiteral("dhanyavad"), QStringLiteral("thank you")},
            {QStringLiteral("dhanyawad"), QStringLiteral("thank you")},
            {QStringLiteral("shukriya"), QStringLiteral("thank you")},
            {QStringLiteral("namaskar"), QStringLiteral("good afternoon")},
            {QStringLiteral("kripya"), QStringLiteral("please")},
            {QStringLiteral("aap kaise hai"),
             QStringLiteral("how are you")},
            {QStringLiteral("theek hai"), QStringLiteral("okay")},
            {QStringLiteral("theek aahe"), QStringLiteral("okay")},
        };
        static const QString enLang = QStringLiteral("en");
        const QHash<QString, int>& enIdx = indexFor(enLang);
        for (auto it = alias.constBegin(); it != alias.constEnd(); ++it) {
            auto target = enIdx.constFind(it.value());
            if (target != enIdx.constEnd() && !m.contains(it.key()))
                m.insert(it.key(), target.value());
        }
    }
    return cache.insert(lang, m).value();
}
// English contractions expand to dictionary words before lookup,
// so "I don't understand" reaches the "i do not understand"
// phrase instead of marking don't unknown. Only contractions
// whose expansion the dictionary actually knows are listed.
QString expandContractions(const QString& text) {
    static const QHash<QString, QString> map = {
        {QStringLiteral("don't"), QStringLiteral("do not")},
        {QStringLiteral("can't"), QStringLiteral("can not")},
        {QStringLiteral("won't"), QStringLiteral("will not")},
        {QStringLiteral("isn't"), QStringLiteral("is not")},
        {QStringLiteral("aren't"), QStringLiteral("are not")},
        {QStringLiteral("wasn't"), QStringLiteral("was not")},
        {QStringLiteral("weren't"), QStringLiteral("were not")},
        {QStringLiteral("i'm"), QStringLiteral("i am")},
        {QStringLiteral("you're"), QStringLiteral("you are")},
        {QStringLiteral("he's"), QStringLiteral("he is")},
        {QStringLiteral("she's"), QStringLiteral("she is")},
        {QStringLiteral("we're"), QStringLiteral("we are")},
        {QStringLiteral("they're"), QStringLiteral("they are")},
        {QStringLiteral("it's"), QStringLiteral("it is")},
        {QStringLiteral("that's"), QStringLiteral("that is")},
        {QStringLiteral("what's"), QStringLiteral("what is")},
        {QStringLiteral("where's"), QStringLiteral("where is")},
        {QStringLiteral("how's"), QStringLiteral("how is")},
        {QStringLiteral("there's"), QStringLiteral("there is")},
        {QStringLiteral("here's"), QStringLiteral("here is")},
        {QStringLiteral("who's"), QStringLiteral("who is")},
        {QStringLiteral("i'll"), QStringLiteral("i will")},
        {QStringLiteral("you'll"), QStringLiteral("you will")},
        {QStringLiteral("we'll"), QStringLiteral("we will")},
        {QStringLiteral("they'll"), QStringLiteral("they will")},
        {QStringLiteral("hadn't"), QStringLiteral("had not")},
        {QStringLiteral("hasn't"), QStringLiteral("has not")},
        {QStringLiteral("haven't"), QStringLiteral("have not")},
        {QStringLiteral("didn't"), QStringLiteral("did not")},
        {QStringLiteral("doesn't"), QStringLiteral("does not")},
        {QStringLiteral("couldn't"), QStringLiteral("could not")},
        {QStringLiteral("shouldn't"), QStringLiteral("should not")},
        {QStringLiteral("wouldn't"), QStringLiteral("would not")},
        {QStringLiteral("mustn't"), QStringLiteral("must not")},
        {QStringLiteral("let's"), QStringLiteral("let us")},
        {QStringLiteral("i've"), QStringLiteral("i have")},
        {QStringLiteral("we've"), QStringLiteral("we have")},
        {QStringLiteral("they've"), QStringLiteral("they have")},
        {QStringLiteral("he'll"), QStringLiteral("he will")},
        {QStringLiteral("she'll"), QStringLiteral("she will")},
        {QStringLiteral("it'll"), QStringLiteral("it will")},
    };
    QString out = text;
    out.replace(QChar(0x2019), QLatin1Char('\''));
    static const QRegularExpression re(
        QStringLiteral("\\b[A-Za-z]+'[A-Za-z]+\\b"));
    QString result;
    qsizetype last = 0;
    auto it = re.globalMatch(out);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const QString exp = map.value(m.captured().toLower());
        if (exp.isEmpty()) continue;
        result += out.mid(last, m.capturedStart() - last) + exp;
        last = m.capturedEnd();
    }
    result += out.mid(last);
    return result;
}
// Candidate root words for a derived English form, most specific
// first: stories->story, books->book, reading->read,
// running->run, bigger->big, slowly->slow. The caller only
// accepts a candidate the dictionary actually contains, and
// marks the match derived — the target is the root's gloss, no
// inflection is invented in Hindi/Marathi.
QStringList stemCandidates(const QString& w) {
    QStringList out;
    auto add = [&out](const QString& c) {
        if (c.size() >= 3 && !out.contains(c)) out << c;
    };
    auto undouble = [](QString c) {
        if (c.size() >= 2 && c[c.size() - 1] == c[c.size() - 2]
            && !QStringLiteral("aeiou").contains(c[c.size() - 1]))
            c.chop(1);
        return c;
    };
    if (w.endsWith(QStringLiteral("'s"))) add(w.left(w.size() - 2));
    if (w.endsWith(QStringLiteral("s'"))) add(w.left(w.size() - 2));
    if (w.endsWith(QStringLiteral("iness")))
        add(w.left(w.size() - 5) + QLatin1Char('y')); // happiness
    else if (w.endsWith(QStringLiteral("ness")))
        add(w.left(w.size() - 4)); // kindness -> kind
    if (w.endsWith(QStringLiteral("ful")))
        add(w.left(w.size() - 3)); // careful -> care
    if (w.endsWith(QStringLiteral("less")))
        add(w.left(w.size() - 4)); // careless -> care
    if (w.endsWith(QStringLiteral("able")))
        add(w.left(w.size() - 4)); // readable -> read
    if (w.endsWith(QStringLiteral("iest")))
        add(w.left(w.size() - 4) + QLatin1Char('y')); // happiest
    else if (w.endsWith(QStringLiteral("ier")))
        add(w.left(w.size() - 3) + QLatin1Char('y')); // happier
    if (w.endsWith(QStringLiteral("ily")))
        add(w.left(w.size() - 3) + QLatin1Char('y')); // happily
    if (w.endsWith(QStringLiteral("ies"))) add(w.left(w.size() - 3) + QLatin1Char('y'));
    if (w.endsWith(QStringLiteral("ied"))) add(w.left(w.size() - 3) + QLatin1Char('y'));
    if (w.endsWith(QStringLiteral("ing"))) {
        add(w.left(w.size() - 3));
        add(undouble(w.left(w.size() - 3)));
        add(w.left(w.size() - 3) + QLatin1Char('e'));
    }
    if (w.endsWith(QStringLiteral("ed"))) {
        add(w.left(w.size() - 2));
        add(undouble(w.left(w.size() - 2)));
        add(w.left(w.size() - 1)); // loved -> love
    }
    if (w.endsWith(QStringLiteral("est"))) {
        add(w.left(w.size() - 3));
        add(undouble(w.left(w.size() - 3)));
    } else if (w.endsWith(QStringLiteral("er"))) {
        add(w.left(w.size() - 2));
        add(undouble(w.left(w.size() - 2)));
    }
    if (w.endsWith(QStringLiteral("ly"))) add(w.left(w.size() - 2));
    if (w.endsWith(QStringLiteral("es"))) add(w.left(w.size() - 2));
    if (w.endsWith(QLatin1Char('s'))
        && !w.endsWith(QStringLiteral("ss")))
        add(w.left(w.size() - 1));
    return out;
}
// Irregular English forms whose root the dictionary contains:
// went -> go, better -> good, feet -> foot. The match is flagged
// derived and glossed with the root, exactly like regular stems —
// no Hindi/Marathi inflection is invented.
const QHash<QString, QString>& irregularForms() {
    static const QHash<QString, QString> map = {
        {QStringLiteral("went"), QStringLiteral("go")},
        {QStringLiteral("gone"), QStringLiteral("go")},
        {QStringLiteral("came"), QStringLiteral("come")},
        {QStringLiteral("ate"), QStringLiteral("eat")},
        {QStringLiteral("drank"), QStringLiteral("drink")},
        {QStringLiteral("saw"), QStringLiteral("see")},
        {QStringLiteral("heard"), QStringLiteral("hear")},
        {QStringLiteral("spoke"), QStringLiteral("speak")},
        {QStringLiteral("wrote"), QStringLiteral("write")},
        {QStringLiteral("ran"), QStringLiteral("run")},
        {QStringLiteral("slept"), QStringLiteral("sleep")},
        {QStringLiteral("gave"), QStringLiteral("give")},
        {QStringLiteral("took"), QStringLiteral("take")},
        {QStringLiteral("bought"), QStringLiteral("buy")},
        {QStringLiteral("sold"), QStringLiteral("sell")},
        {QStringLiteral("taught"), QStringLiteral("teach")},
        {QStringLiteral("thought"), QStringLiteral("think")},
        {QStringLiteral("brought"), QStringLiteral("bring")},
        {QStringLiteral("began"), QStringLiteral("begin")},
        {QStringLiteral("met"), QStringLiteral("meet")},
        {QStringLiteral("sent"), QStringLiteral("send")},
        {QStringLiteral("paid"), QStringLiteral("pay")},
        {QStringLiteral("chose"), QStringLiteral("choose")},
        {QStringLiteral("felt"), QStringLiteral("feel")},
        {QStringLiteral("said"), QStringLiteral("say")},
        {QStringLiteral("made"), QStringLiteral("make")},
        {QStringLiteral("knew"), QStringLiteral("know")},
        {QStringLiteral("better"), QStringLiteral("good")},
        {QStringLiteral("best"), QStringLiteral("good")},
        {QStringLiteral("worse"), QStringLiteral("bad")},
        {QStringLiteral("worst"), QStringLiteral("bad")},
        {QStringLiteral("men"), QStringLiteral("man")},
        {QStringLiteral("women"), QStringLiteral("woman")},
        {QStringLiteral("feet"), QStringLiteral("foot")},
        {QStringLiteral("teeth"), QStringLiteral("tooth")},
        {QStringLiteral("left"), QStringLiteral("leave")},
        {QStringLiteral("became"), QStringLiteral("become")},
        {QStringLiteral("drove"), QStringLiteral("drive")},
        {QStringLiteral("flew"), QStringLiteral("fly")},
        {QStringLiteral("swam"), QStringLiteral("swim")},
        {QStringLiteral("sang"), QStringLiteral("sing")},
        {QStringLiteral("threw"), QStringLiteral("throw")},
        {QStringLiteral("caught"), QStringLiteral("catch")},
        {QStringLiteral("broke"), QStringLiteral("break")},
        {QStringLiteral("wore"), QStringLiteral("wear")},
        {QStringLiteral("forgot"), QStringLiteral("forget")},
        {QStringLiteral("understood"), QStringLiteral("understand")},
        {QStringLiteral("sat"), QStringLiteral("sit")},
        {QStringLiteral("stood"), QStringLiteral("stand")},
        {QStringLiteral("wives"), QStringLiteral("wife")},
    };
    return map;
}
bool isPunctOnly(const QString& w) {
    for (QChar c : w) if (c.isLetterOrNumber()) return false;
    return !w.isEmpty();
}
// Devanagari digits (०-९) read as the same numbers: parsing
// uses the ASCII form, the result keeps the typed glyphs.
bool isAllCaps(const QString& w) {
    int letters = 0;
    for (QChar c : w) {
        if (!c.isLetter()) continue;
        ++letters;
        if (!c.isUpper()) return false;
    }
    return letters > 1;
}
QString asciiDigits(QString text) {
    for (QChar& c : text)
        if (c.unicode() >= 0x0966 && c.unicode() <= 0x096F)
            c = QChar(char16_t(u'0' + (c.unicode() - 0x0966)));
    return text;
}
// Optimal-string-alignment Damerau distance: an adjacent
// transposition ("freind" -> "friend") costs one edit, not two.
// Returns maxDist + 1 as soon as the length gap alone exceeds it.
int editDistance(const QString& a, const QString& b, int maxDist) {
    const int n = int(a.size()), m = int(b.size());
    if (qAbs(n - m) > maxDist) return maxDist + 1;
    QVector<QVector<int>> d(n + 1, QVector<int>(m + 1));
    for (int i = 0; i <= n; ++i) d[i][0] = i;
    for (int j = 0; j <= m; ++j) d[0][j] = j;
    for (int i = 1; i <= n; ++i)
        for (int j = 1; j <= m; ++j) {
            const int cost = a[i - 1] == b[j - 1] ? 0 : 1;
            d[i][j] = qMin(qMin(d[i - 1][j] + 1, d[i][j - 1] + 1),
                           d[i - 1][j - 1] + cost);
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2]
                && a[i - 2] == b[j - 1])
                d[i][j] = qMin(d[i][j], d[i - 2][j - 2] + 1);
        }
    return d[n][m];
}

// Spoken number forms the dictionary honestly knows: an exact
// table (0-99, Hindi/Marathi irregulars stored per number, plus
// hundred/thousand/lakh/crore/arab) and composition from those
// exact parts on the Indian scale (दो सौ पचास, दोनशे पन्नास,
// एक लाख एक) or the English thousand/million scale. Outside
// the composed range it returns empty rather than inventing a
// form; the digit itself still passes through in translation,
// this only adds the spoken word.
QPair<QString, QString> numberForm(qint64 n, const QString& lang) {
    static const QHash<qint64, QStringList> table = {
        {0, {"zero", "शून्य", "shoonya", "शून्य", "shoonya"}},
        {1, {"one", "एक", "ek", "एक", "ek"}},
        {2, {"two", "दो", "do", "दोन", "don"}},
        {3, {"three", "तीन", "teen", "तीन", "teen"}},
        {4, {"four", "चार", "chaar", "चार", "chaar"}},
        {5, {"five", "पाँच", "paanch", "पाच", "paach"}},
        {6, {"six", "छह", "chhah", "सहा", "sahaa"}},
        {7, {"seven", "सात", "saat", "सात", "saat"}},
        {8, {"eight", "आठ", "aath", "आठ", "aath"}},
        {9, {"nine", "नौ", "nau", "नऊ", "nau"}},
        {10, {"ten", "दस", "das", "दहा", "dahaa"}},
        {11, {"eleven", "ग्यारह", "gyaarah", "अकरा", "akraa"}},
        {12, {"twelve", "बारह", "baarah", "बारा", "baaraa"}},
        {13, {"thirteen", "तेरह", "terah", "तेरा", "teraa"}},
        {14, {"fourteen", "चौदह", "chaudah", "चौदा", "chaudaa"}},
        {15, {"fifteen", "पंद्रह", "pandrah", "पंधरा", "pandhraa"}},
        {16, {"sixteen", "सोलह", "solah", "सोळा", "solaa"}},
        {17, {"seventeen", "सत्रह", "satrah", "सतरा", "satraa"}},
        {18, {"eighteen", "अठारह", "athaarah", "अठरा", "athraa"}},
        {19, {"nineteen", "उन्नीस", "unnees", "एकोणीस", "ekonis"}},
        {20, {"twenty", "बीस", "bees", "वीस", "vees"}},
        {21, {"twenty-one", "इक्कीस", "ikkees", "एकवीस", "ekvees"}},
        {22, {"twenty-two", "बाईस", "baais", "बावीस", "baavees"}},
        {23, {"twenty-three", "तेईस", "teeis", "तेवीस", "tevees"}},
        {24, {"twenty-four", "चौबीस", "chaubees", "चोवीस", "chovees"}},
        {25, {"twenty-five", "पच्चीस", "pachchees", "पंचवीस", "panchvees"}},
        {26, {"twenty-six", "छब्बीस", "chhabbees", "सव्वीस", "savvees"}},
        {27, {"twenty-seven", "सत्ताईस", "sattaaeis", "सत्तावीस", "sattaavees"}},
        {28, {"twenty-eight", "अट्ठाईस", "atthaaeis", "अठ्ठावीस", "atthaavees"}},
        {29, {"twenty-nine", "उनतीस", "untees", "एकोणतीस", "ekontees"}},
        {30, {"thirty", "तीस", "tees", "तीस", "tees"}},
        {31, {"thirty-one", "इकतीस", "iktis", "एकतीस", "ektees"}},
        {32, {"thirty-two", "बत्तीस", "battis", "बत्तीस", "battees"}},
        {33, {"thirty-three", "तैंतीस", "taintis", "तेहतीस", "tehtees"}},
        {34, {"thirty-four", "चौंतीस", "chauntis", "चौतीस", "chautees"}},
        {35, {"thirty-five", "पैंतीस", "paintis", "पस्तीस", "pastees"}},
        {36, {"thirty-six", "छत्तीस", "chhattis", "छत्तीस", "chhattees"}},
        {37, {"thirty-seven", "सैंतीस", "saintis", "सदतीस", "sadtees"}},
        {38, {"thirty-eight", "अड़तीस", "adtis", "अडतीस", "adtees"}},
        {39, {"thirty-nine", "उनतालीस", "untaalis", "एकोणचाळीस", "ekonchaalees"}},
        {40, {"forty", "चालीस", "chaalees", "चाळीस", "chaalees"}},
        {41, {"forty-one", "इकतालीस", "iktaalis", "एकेचाळीस", "ekechaalees"}},
        {42, {"forty-two", "बयालीस", "bayaalis", "बेचाळीस", "bechaalees"}},
        {43, {"forty-three", "तैंतालीस", "taintaalis", "त्रेचाळीस", "trechaalees"}},
        {44, {"forty-four", "चौवालीस", "chauvaalis", "चव्वेचाळीस", "chavvechaalees"}},
        {45, {"forty-five", "पैंतालीस", "paintaalis", "पंचेचाळीस", "panchechaalees"}},
        {46, {"forty-six", "छियालीस", "chhiyaalis", "शेहेचाळीस", "shehechaalees"}},
        {47, {"forty-seven", "सैंतालीस", "saintaalis", "सत्तेचाळीस", "sattechaalees"}},
        {48, {"forty-eight", "अड़तालीस", "adtaalis", "अठ्ठेचाळीस", "atthechaalees"}},
        {49, {"forty-nine", "उनचास", "unchaas", "एकोणपन्नास", "ekonpannaas"}},
        {50, {"fifty", "पचास", "pachaas", "पन्नास", "pannaas"}},
        {51, {"fifty-one", "इक्यावन", "ikyaavan", "एकावन्न", "ekaavanna"}},
        {52, {"fifty-two", "बावन", "baavan", "बावन्न", "baavanna"}},
        {53, {"fifty-three", "तिरेपन", "tirepan", "त्रेपन्न", "trepanna"}},
        {54, {"fifty-four", "चौवन", "chauvan", "चौपन्न", "chaupanna"}},
        {55, {"fifty-five", "पचपन", "pachpan", "पंचावन्न", "panchaavanna"}},
        {56, {"fifty-six", "छप्पन", "chhappan", "छप्पन्न", "chhappanna"}},
        {57, {"fifty-seven", "सत्तावन", "sattaavan", "सत्तावन्न", "sattaavanna"}},
        {58, {"fifty-eight", "अट्ठावन", "atthaavan", "अठ्ठावन्न", "atthaavanna"}},
        {59, {"fifty-nine", "उनसठ", "unsath", "एकोणसाठ", "ekonsaath"}},
        {60, {"sixty", "साठ", "saath", "साठ", "saath"}},
        {61, {"sixty-one", "इकसठ", "iksath", "एकसष्ट", "eksasht"}},
        {62, {"sixty-two", "बासठ", "baasath", "बासष्ट", "baasasht"}},
        {63, {"sixty-three", "तिरेसठ", "tiresath", "त्रेसष्ट", "tresasht"}},
        {64, {"sixty-four", "चौंसठ", "chaunsath", "चौसष्ट", "chausasht"}},
        {65, {"sixty-five", "पैंसठ", "painsath", "पासष्ट", "paasasht"}},
        {66, {"sixty-six", "छियासठ", "chhiyaasath", "सहासष्ट", "sahaasasht"}},
        {67, {"sixty-seven", "सड़सठ", "sadsath", "सदुसष्ट", "sadusasht"}},
        {68, {"sixty-eight", "अड़सठ", "adsath", "अडुसष्ट", "adusasht"}},
        {69, {"sixty-nine", "उनहत्तर", "unhattar", "एकोणसत्तर", "ekonsattar"}},
        {70, {"seventy", "सत्तर", "sattar", "सत्तर", "sattar"}},
        {71, {"seventy-one", "इकहत्तर", "ikhattar", "एकाहत्तर", "ekaahattar"}},
        {72, {"seventy-two", "बहत्तर", "bahattar", "बाहत्तर", "baahattar"}},
        {73, {"seventy-three", "तिहत्तर", "tihattar", "त्र्याहत्तर", "tryaahattar"}},
        {74, {"seventy-four", "चौहत्तर", "chauhattar", "चौऱ्याहत्तर", "chauryaahattar"}},
        {75, {"seventy-five", "पचहत्तर", "pachhattar", "पंचाहत्तर", "panchaahattar"}},
        {76, {"seventy-six", "छिहत्तर", "chhihattar", "शहात्तर", "shahaattar"}},
        {77, {"seventy-seven", "सतहत्तर", "satahattar", "सत्याहत्तर", "satyaahattar"}},
        {78, {"seventy-eight", "अठहत्तर", "athhattar", "अठ्ठ्याहत्तर", "atthyaahattar"}},
        {79, {"seventy-nine", "उनासी", "unaasi", "एकोणऐंशी", "ekonainshi"}},
        {80, {"eighty", "अस्सी", "assi", "ऐंशी", "ainshi"}},
        {81, {"eighty-one", "इक्यासी", "ikyaasi", "एक्याऐंशी", "ekyaainshi"}},
        {82, {"eighty-two", "बयासी", "bayaasi", "ब्याऐंशी", "byaainshi"}},
        {83, {"eighty-three", "तिरासी", "tiraasi", "त्र्याऐंशी", "tryaainshi"}},
        {84, {"eighty-four", "चौरासी", "chauraasi", "चौऱ्याऐंशी", "chauryaainshi"}},
        {85, {"eighty-five", "पचासी", "pachaasi", "पंच्याऐंशी", "panchyaainshi"}},
        {86, {"eighty-six", "छियासी", "chhiyaasi", "शहाऐंशी", "shahaainshi"}},
        {87, {"eighty-seven", "सत्तासी", "sattaasi", "सत्याऐंशी", "satyaainshi"}},
        {88, {"eighty-eight", "अट्ठासी", "atthaasi", "अठ्ठ्याऐंशी", "atthyaainshi"}},
        {89, {"eighty-nine", "नवासी", "navaasi", "एकोणनव्वद", "ekonnavvad"}},
        {90, {"ninety", "नब्बे", "nabbe", "नव्वद", "navvad"}},
        {91, {"ninety-one", "इक्यानवे", "ikyaanve", "एक्क्याण्णव", "ekkyaannav"}},
        {92, {"ninety-two", "बानवे", "baanve", "ब्याण्णव", "byaannav"}},
        {93, {"ninety-three", "तिरानवे", "tiraanve", "त्र्याण्णव", "tryaannav"}},
        {94, {"ninety-four", "चौरानवे", "chauraanve", "चौऱ्याण्णव", "chauryaannav"}},
        {95, {"ninety-five", "पचानवे", "pachaanve", "पंच्याण्णव", "panchyaannav"}},
        {96, {"ninety-six", "छियानवे", "chhiyaanve", "शहाण्णव", "shahaannav"}},
        {97, {"ninety-seven", "सत्तानवे", "sattaanve", "सत्याण्णव", "satyaannav"}},
        {98, {"ninety-eight", "अट्ठानवे", "atthaanve", "अठ्ठ्याण्णव", "atthyaannav"}},
        {99, {"ninety-nine", "निन्यानवे", "ninyaanve", "नव्व्याण्णव", "navvyaannav"}},
        {100, {"hundred", "सौ", "sau", "शंभर", "shambhar"}},
        {1000, {"thousand", "हज़ार", "hazaar", "हजार", "hazaar"}},
        {100000, {"lakh", "लाख", "laakh", "लाख", "laakh"}},
        {10000000, {"crore", "करोड़", "karod", "कोटी", "kotee"}},
        {1000000000, {"billion", "अरब", "arab", "अब्ज", "abja"}},
    };
    auto pick = [&lang](const QStringList& row) {
        if (lang == QStringLiteral("hi")) return qMakePair(row[1], row[2]);
        if (lang == QStringLiteral("mr")) return qMakePair(row[3], row[4]);
        return qMakePair(row[0], QString());
    };
    if (n < 0) {
        const QPair<QString, QString> rest = numberForm(-n, lang);
        if (rest.first.isEmpty()) return {};
        const QPair<QString, QString> minus =
            lang == QStringLiteral("hi")
                ? qMakePair(QStringLiteral("ऋण"),
                            QStringLiteral("rin"))
            : lang == QStringLiteral("mr")
                ? qMakePair(QStringLiteral("वजा"),
                            QStringLiteral("vajaa"))
                : qMakePair(QStringLiteral("minus"), QString());
        return {minus.first + QLatin1Char(' ') + rest.first,
                minus.second.isEmpty() || rest.second.isEmpty()
                    ? QString()
                    : minus.second + QLatin1Char(' ')
                          + rest.second};
    }
    auto it = table.constFind(n);
    if (it != table.constEnd()) return pick(it.value());
    // English compounds are algorithmic and exact (two hundred
    // fifty, one million); compose them fully.
    if (lang == QStringLiteral("en") && n > 20 && n < 1000000000000LL) {
        auto under100 = [](qint64 v) -> QString {
            if (table.contains(v)) return table.value(v)[0];
            return table.value(v / 10 * 10)[0] + QLatin1Char('-')
                + table.value(v % 10)[0];
        };
        std::function<QString(qint64)> under1000 =
            [&](qint64 v) -> QString {
            if (v < 100) return under100(v);
            QString out = table.value(v / 100)[0]
                + QStringLiteral(" hundred");
            if (v % 100) out += QLatin1Char(' ') + under100(v % 100);
            return out;
        };
        QStringList parts;
        qint64 rest = n;
        for (const auto& scale :
             {QPair<qint64, QString>{1000000000LL,
                                      QStringLiteral("billion")},
              {1000000LL, QStringLiteral("million")},
              {1000LL, QStringLiteral("thousand")}}) {
            if (rest >= scale.first) {
                parts << under1000(rest / scale.first)
                             + QLatin1Char(' ') + scale.second;
                rest %= scale.first;
            }
        }
        if (rest > 0) parts << under1000(rest);
        return {parts.join(QLatin1Char(' ')), QString()};
    }
    // Hindi/Marathi compose on the Indian scale from parts the
    // table stores exactly: arab/crore/lakh/thousand multipliers
    // are themselves exact table forms (एक सौ एक करोड़), the
    // hundred part is दो सौ / fused दोनशे, and the remainder is
    // the exact 1-99 form (दो सौ पचास, दोनशे पन्नास). Nothing is
    // half-remembered: every piece comes from the table above.
    if ((lang == QStringLiteral("hi") || lang == QStringLiteral("mr"))
        && n > 100 && n < 1000000000000LL) {
        QStringList words, romans;
        auto addPart = [&](const QPair<QString, QString>& part) {
            words << part.first;
            romans << part.second;
        };
        qint64 rest = n;
        for (qint64 scale :
             {1000000000LL, 10000000LL, 100000LL, 1000LL}) {
            if (rest >= scale) {
                const QPair<QString, QString> mult =
                    numberForm(rest / scale, lang);
                const QPair<QString, QString> unit =
                    pick(table.value(scale));
                if (mult.first.isEmpty()) return {};
                addPart({mult.first + QLatin1Char(' ') + unit.first,
                         mult.second + QLatin1Char(' ')
                             + unit.second});
                rest %= scale;
            }
        }
        if (rest >= 100) {
            const qint64 mult = rest / 100;
            if (lang == QStringLiteral("mr")) {
                // Marathi hundreds are fused (एकशे, दोनशे...);
                // exact 100 alone is शंभर from the table.
                static const QHash<qint64, QPair<QString, QString>>
                    fused = {
                    {1, {"एकशे", "ekashe"}}, {2, {"दोनशे", "donashe"}},
                    {3, {"तीनशे", "teenshe"}}, {4, {"चारशे", "chaarshe"}},
                    {5, {"पाचशे", "paachshe"}}, {6, {"सहाशे", "sahashe"}},
                    {7, {"सातशे", "saatshe"}}, {8, {"आठशे", "aathshe"}},
                    {9, {"नऊशे", "naushe"}}};
                addPart(fused.value(mult));
            } else {
                const QPair<QString, QString> m =
                    pick(table.value(mult));
                const QPair<QString, QString> unit =
                    pick(table.value(100));
                addPart({m.first + QLatin1Char(' ') + unit.first,
                         m.second + QLatin1Char(' ') + unit.second});
            }
            rest %= 100;
        }
        if (rest > 0) addPart(pick(table.value(rest)));
        return {words.join(QLatin1Char(' ')),
                romans.join(QLatin1Char(' '))};
    }
    return {};
}
// Ordinals: stored Hindi/Marathi forms (1-30, tens, 100,
// 1000); English composes beyond the table exactly.
QPair<QString, QString> ordinalForm(qint64 n, const QString& lang) {
    static const QHash<qint64, QStringList> table = {
        {1, {"first", "पहला", "pahla", "पहिला", "pahilaa"}},
        {2, {"second", "दूसरा", "doosra", "दुसरा", "dusraa"}},
        {3, {"third", "तीसरा", "teesra", "तिसरा", "tisraa"}},
        {4, {"fourth", "चौथा", "chautha", "चौथा", "chauthaa"}},
        {5, {"fifth", "पाँचवाँ", "paanchvaan", "पाचवा", "paachvaa"}},
        {6, {"sixth", "छठा", "chhatha", "सहावा", "sahaavaa"}},
        {7, {"seventh", "सातवाँ", "saatvaan", "सातवा", "saatvaa"}},
        {8, {"eighth", "आठवाँ", "aathvaan", "आठवा", "aathvaa"}},
        {9, {"ninth", "नौवाँ", "nauvaan", "नववा", "navvaa"}},
        {10, {"tenth", "दसवाँ", "dasvaan", "दहावा", "dahaavaa"}},
        {11, {"eleventh", "ग्यारहवाँ", "gyaarahvaan", "अकरावा", "akraavaa"}},
        {12, {"twelfth", "बारहवाँ", "baarahvaan", "बारावा", "baaraavaa"}},
        {13, {"thirteenth", "तेरहवाँ", "terahvaan", "तेरावा", "teraavaa"}},
        {14, {"fourteenth", "चौदहवाँ", "chaudahvaan", "चौदावा", "chaudaavaa"}},
        {15, {"fifteenth", "पंद्रहवाँ", "pandrahvaan", "पंधरावा", "pandhraavaa"}},
        {16, {"sixteenth", "सोलहवाँ", "solahvaan", "सोळावा", "solaavaa"}},
        {17, {"seventeenth", "सत्रहवाँ", "satrahvaan", "सतरावा", "satraavaa"}},
        {18, {"eighteenth", "अठारहवाँ", "athaarahvaan", "अठरावा", "athraavaa"}},
        {19, {"nineteenth", "उन्नीसवाँ", "unneesvaan", "एकोणिसावा", "ekonisaavaa"}},
        {20, {"twentieth", "बीसवाँ", "beesvaan", "विसावा", "visaavaa"}},
        {21, {"twenty-first", "इक्कीसवाँ", "ikkeesvaan", "एकविसावा", "ekvisaavaa"}},
        {22, {"twenty-second", "बाईसवाँ", "baaisvaan", "बाविसावा", "baavisaavaa"}},
        {23, {"twenty-third", "तेईसवाँ", "teeisvaan", "तेविसावा", "tevisaavaa"}},
        {24, {"twenty-fourth", "चौबीसवाँ", "chaubeesvaan", "चोविसावा", "chovisaavaa"}},
        {25, {"twenty-fifth", "पच्चीसवाँ", "pachcheesvaan", "पंचविसावा", "panchvisaavaa"}},
        {26, {"twenty-sixth", "छब्बीसवाँ", "chhabbeesvaan", "सव्विसावा", "savvisaavaa"}},
        {27, {"twenty-seventh", "सत्ताईसवाँ", "sattaaeisvaan", "सत्ताविसावा", "sattaavisaavaa"}},
        {28, {"twenty-eighth", "अट्ठाईसवाँ", "atthaaeisvaan", "अठ्ठाविसावा", "atthaavisaavaa"}},
        {29, {"twenty-ninth", "उनतीसवाँ", "unteesvaan", "एकोणतिसावा", "ekontisaavaa"}},
        {30, {"thirtieth", "तीसवाँ", "teesvaan", "तिसावा", "tisaavaa"}},
        {40, {"fortieth", "चालीसवाँ", "chaaleesvaan", "चाळिसावा", "chaalisaavaa"}},
        {50, {"fiftieth", "पचासवाँ", "pachaasvaan", "पन्नासावा", "pannaasaavaa"}},
        {60, {"sixtieth", "साठवाँ", "saathvaan", "साठावा", "saathaavaa"}},
        {70, {"seventieth", "सत्तरवाँ", "sattarvaan", "सत्तरावा", "sattaraavaa"}},
        {80, {"eightieth", "अस्सीवाँ", "asseevaan", "ऐंशीवा", "ainshivaa"}},
        {90, {"ninetieth", "नब्बेवाँ", "nabbeyvaan", "नव्वदावा", "navvadaavaa"}},
        {100, {"hundredth", "सौवाँ", "sauvaan", "शंभरावा", "shambharaavaa"}},
        {1000, {"thousandth", "हज़ारवाँ", "hazaarvaan", "हजारावा", "hazaaraavaa"}},
    };
    auto it = table.constFind(n);
    if (it != table.constEnd()) {
        const QStringList& row = it.value();
        if (lang == QStringLiteral("hi")) return {row[1], row[2]};
        if (lang == QStringLiteral("mr")) return {row[3], row[4]};
        if (lang == QStringLiteral("en")) return {row[0], QString()};
        return {};
    }
    // English ordinals beyond the table compose exactly
    // (thirty-first, two hundred fiftieth); Hindi/Marathi stop
    // at the stored forms above rather than guessing.
    if (lang == QStringLiteral("en") && n > 20 && n < 1000000) {
        const QString cardinal = numberForm(n, lang).first;
        if (cardinal.isEmpty()) return {};
        // Only the last word changes: twenty-five -> twenty-fifth,
        // two hundred fifty -> two hundred fiftieth.
        const qsizetype cut = qMax(cardinal.lastIndexOf(QLatin1Char(' ')),
                                   cardinal.lastIndexOf(QLatin1Char('-')));
        const QString head = cut >= 0 ? cardinal.left(cut + 1)
                                      : QString();
        const QString tail = cut >= 0 ? cardinal.mid(cut + 1)
                                      : cardinal;
        static const QHash<QString, QString> tailOrdinal = {
            {"one", "first"}, {"two", "second"}, {"three", "third"},
            {"five", "fifth"}, {"eight", "eighth"}, {"nine", "ninth"},
            {"twelve", "twelfth"}, {"twenty", "twentieth"},
            {"thirty", "thirtieth"}, {"forty", "fortieth"},
            {"fifty", "fiftieth"}, {"sixty", "sixtieth"},
            {"seventy", "seventieth"}, {"eighty", "eightieth"},
            {"ninety", "ninetieth"}, {"hundred", "hundredth"},
            {"thousand", "thousandth"}};
        const QString ord = tailOrdinal.value(
            tail, tail + QStringLiteral("th"));
        return {head + ord, QString()};
    }
    return {};
}
// Join a spoken form with a following unit word, keeping the
// romanisation only when both halves have one.
QPair<QString, QString> joinForm(const QPair<QString, QString>& a,
                                 const QPair<QString, QString>& b,
                                 const QString& lang) {
    if (a.first.isEmpty() || b.first.isEmpty()) return {};
    QString roman;
    if (lang != QStringLiteral("en")) {
        if (a.second.isEmpty() || b.second.isEmpty()) return {a.first + QLatin1Char(' ') + b.first, QString()};
        roman = a.second + QLatin1Char(' ') + b.second;
    }
    return {a.first + QLatin1Char(' ') + b.first, roman};
}
QPair<QString, QString> wordForm(const QString& en,
                                 const QString& lang) {
    auto it = indexFor(QStringLiteral("en")).constFind(en);
    if (it == indexFor(QStringLiteral("en")).constEnd()) return {};
    const Entry& e = entries()[it.value()];
    return {field(e, lang), romanOf(e, lang)};
}
bool validLang(const QString& lang) {
    return lang == QStringLiteral("en") || lang == QStringLiteral("hi")
        || lang == QStringLiteral("mr");
}
// Decimal spoken form: integer part via the number table, then
// point/dashamlav/dashaansh, then each fractional digit. Any
// part the table does not know refuses the whole form.
QPair<QString, QString> decimalForm(const QString& text,
                                    const QString& lang) {
    static const QRegularExpression re(
        QStringLiteral("^([0-9]+)\\.([0-9]+)$"));
    QString trimmed = asciiDigits(text.trimmed());
    if (trimmed.startsWith(QLatin1Char('-'))) {
        // -3.5 -> ऋण तीन दशमलव पाँच, composed like negative
        // integers; the rest must still be a known decimal.
        const QPair<QString, QString> rest =
            decimalForm(trimmed.mid(1), lang);
        if (rest.first.isEmpty()) return {};
        const QPair<QString, QString> minus =
            lang == QStringLiteral("hi")
                ? qMakePair(QStringLiteral("ऋण"),
                            QStringLiteral("rin"))
            : lang == QStringLiteral("mr")
                ? qMakePair(QStringLiteral("वजा"),
                            QStringLiteral("vajaa"))
                : qMakePair(QStringLiteral("minus"), QString());
        return joinForm(minus, rest, lang);
    }
    const QRegularExpressionMatch m = re.match(trimmed);
    if (!m.hasMatch() || !validLang(lang)) return {};
    bool ok = false;
    const qint64 whole = m.captured(1).toLongLong(&ok);
    if (!ok) return {};
    QPair<QString, QString> out = numberForm(whole, lang);
    if (out.first.isEmpty()) return {};
    const QPair<QString, QString> point =
        lang == QStringLiteral("hi")
            ? qMakePair(QStringLiteral("दशमलव"),
                        QStringLiteral("dashamlav"))
        : lang == QStringLiteral("mr")
            ? qMakePair(QStringLiteral("दशांश"),
                        QStringLiteral("dashaansh"))
            : qMakePair(QStringLiteral("point"), QString());
    out = joinForm(out, point, lang);
    for (QChar d : m.captured(2)) {
        out = joinForm(out, numberForm(d.digitValue(), lang), lang);
        if (out.first.isEmpty()) return {};
    }
    return out;
}
QPair<QString, QString> fractionForm(const QString& text,
                                     const QString& lang) {
    static const QHash<QString, QStringList> table = {
        {"1/2", {"half", "आधा", "aadha", "अर्धा", "ardhaa"}},
        {"1/4", {"quarter", "चौथाई", "chauthaai", "पाव", "paav"}},
        {"3/4", {"three quarters", "पौन", "paun", "पाऊण", "paaun"}},
        {"1/3", {"one third", "तिहाई", "tihaai", "एक तृतीयांश",
                 "ek triteeyaansh"}},
        {"2/3", {"two thirds", "दो तिहाई", "do tihaai",
                 "दोन तृतीयांश", "don triteeyaansh"}},
        {"3/2", {"one and a half", "डेढ़", "dedh", "दीड", "deed"}},
        {"5/2", {"two and a half", "ढाई", "dhaai", "अडीच", "adeech"}},
    };
    if (!validLang(lang)) return {};
    const QString key = asciiDigits(text.trimmed());
    auto it = table.constFind(key);
    if (it != table.constEnd()) {
        const QStringList& row = it.value();
        if (lang == QStringLiteral("hi")) return {row[1], row[2]};
        if (lang == QStringLiteral("mr")) return {row[3], row[4]};
        return {row[0], QString()};
    }
    // General fractions read the school way from exact number
    // forms: Hindi तीन बटा सात, Marathi तीन छेद सात, English
    // three sevenths. Stored special forms above win first;
    // a zero denominator or a part outside the number table
    // refuses instead of inventing a reading.
    static const QRegularExpression re(
        QStringLiteral("^([0-9]+)/([0-9]+)$"));
    const QRegularExpressionMatch m = re.match(key);
    if (!m.hasMatch()) return {};
    const qint64 num = m.captured(1).toLongLong();
    const qint64 den = m.captured(2).toLongLong();
    if (den == 0) return {};
    if (den == 1) return numberForm(num, lang);
    const QPair<QString, QString> n = numberForm(num, lang);
    if (n.first.isEmpty()) return {};
    if (lang == QStringLiteral("en")) {
        const QPair<QString, QString> d = ordinalForm(den, lang);
        if (d.first.isEmpty()) return {};
        return {n.first + QLatin1Char(' ') + d.first
                    + (num == 1 ? QString() : QStringLiteral("s")),
                QString()};
    }
    const QPair<QString, QString> d = numberForm(den, lang);
    if (d.first.isEmpty()) return {};
    const QPair<QString, QString> joiner =
        lang == QStringLiteral("hi")
            ? qMakePair(QStringLiteral("बटा"), QStringLiteral("bata"))
            : qMakePair(QStringLiteral("छेद"), QStringLiteral("chhed"));
    return joinForm(joinForm(n, joiner, lang), d, lang);
}
// Clock time "5:30", "5:30pm", "17:05". Hindi/Marathi compose
// बजकर/वाजून only when both hour and minute forms are in the
// table; English composes fully. am/pm words are stored forms
// (subah/shaam, sakaali/sandhyakaali), not invented.
QPair<QString, QString> timeForm(const QString& text,
                                 const QString& lang) {
    static const QRegularExpression re(QStringLiteral(
        "^([0-9]{1,2}):([0-9]{2})\\s*([aApP][mM])?$"));
    const QRegularExpressionMatch m =
        re.match(asciiDigits(text.trimmed()));
    if (!m.hasMatch() || !validLang(lang)) return {};
    const int hour = m.captured(1).toInt();
    const int minute = m.captured(2).toInt();
    if (hour > 23 || minute > 59) return {};
    const QString suffix = m.captured(3).toLower();
    if (!suffix.isEmpty() && (hour == 0 || hour > 12)) return {};
    QPair<QString, QString> out;
    if (lang == QStringLiteral("en")) {
        const QString h = numberForm(hour == 0 ? 12 : hour, lang).first;
        if (h.isEmpty()) return {};
        // Idiomatic quarter/half past/to, the way the time is
        // actually said; other minutes stay hour + minute.
        // batch998: the idioms belong to the 12-hour clock --
        // a 24-hour time keeps its numeric reading, so 13:45
        // is "thirteen forty-five", never "quarter to
        // fourteen" (the Hindi/Marathi branch below already
        // gates its idioms to hours 1-12 the same way).
        const bool idiomatic = hour <= 12;
        QString body;
        if (idiomatic && minute == 15)
            body = QStringLiteral("quarter past ") + h;
        else if (idiomatic && minute == 30)
            body = QStringLiteral("half past ") + h;
        else if (idiomatic && minute == 45) {
            const int next = hour == 12 || hour == 0 ? 1 : hour + 1;
            body = QStringLiteral("quarter to ")
                + numberForm(next, lang).first;
        } else
            body = minute == 0
                ? h + QStringLiteral(" o'clock")
                : h + QLatin1Char(' ')
                      + (minute < 10
                             ? QStringLiteral("oh ")
                                   + numberForm(minute, lang).first
                             : numberForm(minute, lang).first);
        if (!suffix.isEmpty()) body += QLatin1Char(' ') + suffix;
        return {body, QString()};
    }
    // Hindi/Marathi idiomatic forms for :15/:30/:45 on a
    // 12-hour clock: सवा पाँच / सव्वा पाच, साढ़े पाँच / साडे
    // पाच (डेढ़/दीड and ढाई/अडीच for 1:30 and 2:30), पौने
    // छह / पावणे सहा. Other minutes keep बजकर/वाजून below.
    if (hour >= 1 && hour <= 12
        && (minute == 15 || minute == 30 || minute == 45)) {
        const bool hi = lang == QStringLiteral("hi");
        QPair<QString, QString> body;
        if (minute == 30 && hour == 1)
            body = hi ? qMakePair(QStringLiteral("डेढ़ बजे"),
                                  QStringLiteral("dedh baje"))
                      : qMakePair(QStringLiteral("दीड वाजता"),
                                  QStringLiteral("deed vaajtaa"));
        else if (minute == 30 && hour == 2)
            body = hi ? qMakePair(QStringLiteral("ढाई बजे"),
                                  QStringLiteral("dhaai baje"))
                      : qMakePair(QStringLiteral("अडीच वाजता"),
                                  QStringLiteral("adeech vaajtaa"));
        else {
            const int shown = minute == 45
                ? (hour == 12 ? 1 : hour + 1) : hour;
            const QPair<QString, QString> h =
                numberForm(shown, lang);
            const QPair<QString, QString> lead =
                minute == 15
                    ? (hi ? qMakePair(QStringLiteral("सवा"),
                                      QStringLiteral("savaa"))
                          : qMakePair(QStringLiteral("सव्वा"),
                                      QStringLiteral("savvaa")))
                : minute == 30
                    ? (hi ? qMakePair(QStringLiteral("साढ़े"),
                                      QStringLiteral("saadhe"))
                          : qMakePair(QStringLiteral("साडे"),
                                      QStringLiteral("saade")))
                    : (hi ? qMakePair(QStringLiteral("पौने"),
                                      QStringLiteral("paune"))
                          : qMakePair(QStringLiteral("पावणे"),
                                      QStringLiteral("paavne")));
            const QPair<QString, QString> tail =
                hi ? qMakePair(QStringLiteral("बजे"),
                               QStringLiteral("baje"))
                   : qMakePair(QStringLiteral("वाजता"),
                               QStringLiteral("vaajtaa"));
            body = joinForm(joinForm(lead, h, lang), tail, lang);
        }
        if (body.first.isEmpty() || suffix.isEmpty()) return body;
        const QPair<QString, QString> part =
            hi ? (suffix == QStringLiteral("am")
                      ? qMakePair(QStringLiteral("सुबह"),
                                  QStringLiteral("subah"))
                      : qMakePair(QStringLiteral("शाम"),
                                  QStringLiteral("shaam")))
               : (suffix == QStringLiteral("am")
                      ? qMakePair(QStringLiteral("सकाळी"),
                                  QStringLiteral("sakaali"))
                      : qMakePair(QStringLiteral("संध्याकाळी"),
                                  QStringLiteral("sandhyakaali")));
        return joinForm(part, body, lang);
    }
    const QPair<QString, QString> h = numberForm(hour, lang);
    if (h.first.isEmpty()) return {};
    const QPair<QString, QString> joiner =
        lang == QStringLiteral("hi")
            ? qMakePair(QStringLiteral("बजकर"), QStringLiteral("bajkar"))
            : qMakePair(QStringLiteral("वाजून"), QStringLiteral("vaajoon"));
    const QPair<QString, QString> oclock =
        lang == QStringLiteral("hi")
            ? qMakePair(QStringLiteral("बजे"), QStringLiteral("baje"))
            : qMakePair(QStringLiteral("वाजता"), QStringLiteral("vaajtaa"));
    if (minute == 0) {
        out = joinForm(h, oclock, lang);
    } else {
        const QPair<QString, QString> min = numberForm(minute, lang);
        const QPair<QString, QString> minWord =
            lang == QStringLiteral("hi")
                ? qMakePair(QStringLiteral("मिनट"),
                            QStringLiteral("minat"))
                : qMakePair(QStringLiteral("मिनिटे"),
                            QStringLiteral("minite"));
        out = joinForm(joinForm(h, joiner, lang),
                       joinForm(min, minWord, lang), lang);
    }
    if (out.first.isEmpty() || suffix.isEmpty()) return out;
    const QPair<QString, QString> part =
        lang == QStringLiteral("hi")
            ? (suffix == QStringLiteral("am")
                   ? qMakePair(QStringLiteral("सुबह"),
                               QStringLiteral("subah"))
                   : qMakePair(QStringLiteral("शाम"),
                               QStringLiteral("shaam")))
            : (suffix == QStringLiteral("am")
                   ? qMakePair(QStringLiteral("सकाळी"),
                               QStringLiteral("sakaali"))
                   : qMakePair(QStringLiteral("संध्याकाळी"),
                               QStringLiteral("sandhyakaali")));
    return joinForm(part, out, lang);
}
// Date "19/12/2026", "19-12-2026" or ISO "2026-12-19": day and
// year stay digits, the month is the dictionary's stored name.
// Backend batch728: the date must exist on the calendar —
// day<=31/month<=12 alone spoke "31 February 2026", 29 Feb in
// non-leap years and year 0000 as real dates (also via the
// translate token path), and the two DMY separators could mix
// ("19/12-2026"). QDate validity + a separator backreference
// refuse those; leap day in a leap year still speaks.
QPair<QString, QString> dateForm(const QString& text,
                                 const QString& lang) {
    static const QStringList months = {
        QStringLiteral("january"), QStringLiteral("february"),
        QStringLiteral("march"), QStringLiteral("april"),
        QStringLiteral("may"), QStringLiteral("june"),
        QStringLiteral("july"), QStringLiteral("august"),
        QStringLiteral("september"), QStringLiteral("october"),
        QStringLiteral("november"), QStringLiteral("december")};
    static const QRegularExpression dmy(QStringLiteral(
        "^([0-9]{1,2})([/-])([0-9]{1,2})\\2([0-9]{4})$"));
    static const QRegularExpression iso(QStringLiteral(
        "^([0-9]{4})-([0-9]{1,2})-([0-9]{1,2})$"));
    int day = 0, month = 0;
    QString year;
    if (auto m = dmy.match(asciiDigits(text.trimmed()));
        m.hasMatch()) {
        day = m.captured(1).toInt(); month = m.captured(3).toInt();
        year = m.captured(4);
    } else if (auto m = iso.match(asciiDigits(text.trimmed()));
               m.hasMatch()) {
        year = m.captured(1); month = m.captured(2).toInt();
        day = m.captured(3).toInt();
    } else return {};
    if (!validLang(lang)
        || !QDate(year.toInt(), month, day).isValid())
        return {};
    QPair<QString, QString> mon = wordForm(months[month - 1], lang);
    if (mon.first.isEmpty()) return {};
    if (lang == QStringLiteral("en") && !mon.first.isEmpty())
        mon.first[0] = mon.first[0].toUpper();
    const QString dayS = QString::number(day);
    QString word = dayS + QLatin1Char(' ') + mon.first
        + QLatin1Char(' ') + year;
    QString roman = mon.second.isEmpty()
        ? QString()
        : dayS + QLatin1Char(' ') + mon.second + QLatin1Char(' ')
              + year;
    return {word, roman};
}
// Attached-unit tokens ("5kg", "10km", "2l", "37°c"): the unit
// word is stored, the amount goes through the number table.
QPair<QString, QString> unitForm(const QString& text,
                                 const QString& lang) {
    static const QHash<QString, QStringList> units = {
        {"kg", {"kilogram", "किलोग्राम", "kilograam",
                "किलोग्राम", "kilograam"}},
        {"g", {"gram", "ग्राम", "graam", "ग्राम", "graam"}},
        {"mg", {"milligram", "मिलीग्राम", "mileegraam",
                "मिलीग्राम", "mileegraam"}},
        {"km", {"kilometre", "किलोमीटर", "kilomeetar",
                "किलोमीटर", "kilomeetar"}},
        {"m", {"metre", "मीटर", "meetar", "मीटर", "meetar"}},
        {"cm", {"centimetre", "सेंटीमीटर", "senteemeetar",
                "सेंटीमीटर", "senteemeetar"}},
        {"mm", {"millimetre", "मिलीमीटर", "mileemeetar",
                "मिलीमीटर", "mileemeetar"}},
        {"l", {"litre", "लीटर", "leetar", "लीटर", "leetar"}},
        {"ml", {"millilitre", "मिलीलीटर", "mileeleetar",
                "मिलीलीटर", "mileeleetar"}},
        {"°c", {"degrees celsius", "डिग्री सेल्सियस",
                "digree selsiyas", "डिग्री सेल्सियस",
                "digree selsiyas"}},
        {"°f", {"degrees fahrenheit", "डिग्री फ़ारेनहाइट",
                "digree faarenhaait", "डिग्री फॅरनहाइट",
                "digree pharanhaait"}},
        {"h", {"hours", "घंटे", "ghante", "तास", "taas"}},
        {"min", {"minutes", "मिनट", "minat", "मिनिटे", "minite"}},
        {"sec", {"seconds", "सेकंड", "sekand", "सेकंद", "sekand"}},
    };
    static const QRegularExpression re(QStringLiteral(
        "^(-?[0-9]+(?:\\.[0-9]+)?)(kg|mg|km|cm|mm|ml|min|sec|h|g|m|l|°c|°f)$"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m =
        re.match(asciiDigits(text.trimmed()));
    if (!m.hasMatch() || !validLang(lang)) return {};
    const QStringList& row = units.value(m.captured(2).toLower());
    if (row.isEmpty()) return {};
    const QPair<QString, QString> unit =
        lang == QStringLiteral("hi") ? qMakePair(row[1], row[2])
        : lang == QStringLiteral("mr") ? qMakePair(row[3], row[4])
                                       : qMakePair(row[0], QString());
    bool isInt = false;
    const qint64 amount = m.captured(1).toLongLong(&isInt);
    // Negative amounts compose through the same minus words
    // (-5°c -> ऋण पाँच डिग्री सेल्सियस).
    const QPair<QString, QString> num =
        isInt ? numberForm(amount, lang)
              : decimalForm(m.captured(1), lang);
    return joinForm(num, unit, lang);
}
// Stored IPA for common English headwords (General American,
// broad transcription). Only listed words return anything.
const QHash<QString, QString>& ipaTable() {
    static const QHash<QString, QString> table = {
        {"hello", "həˈloʊ"}, {"thank you", "θæŋk ju"},
        {"please", "pliz"}, {"sorry", "ˈsɑri"}, {"yes", "jɛs"},
        {"no", "noʊ"}, {"good", "ɡʊd"}, {"morning", "ˈmɔrnɪŋ"},
        {"night", "naɪt"}, {"friend", "frɛnd"}, {"water", "ˈwɔtər"},
        {"food", "fud"}, {"house", "haʊs"}, {"home", "hoʊm"},
        {"school", "skul"}, {"book", "bʊk"}, {"time", "taɪm"},
        {"day", "deɪ"}, {"love", "lʌv"}, {"happy", "ˈhæpi"},
        {"beautiful", "ˈbjutɪfəl"}, {"language", "ˈlæŋɡwɪdʒ"},
        {"question", "ˈkwɛstʃən"}, {"answer", "ˈænsər"},
        {"teacher", "ˈtitʃər"}, {"student", "ˈstudənt"},
        {"doctor", "ˈdɑktər"}, {"hospital", "ˈhɑspɪtəl"},
        {"money", "ˈmʌni"}, {"market", "ˈmɑrkɪt"},
        {"city", "ˈsɪti"}, {"village", "ˈvɪlɪdʒ"},
        {"computer", "kəmˈpjutər"}, {"phone", "foʊn"},
        {"weather", "ˈwɛðər"}, {"rain", "reɪn"}, {"sun", "sʌn"},
        {"moon", "mun"}, {"tree", "tri"}, {"flower", "ˈflaʊər"},
        {"dog", "dɔɡ"}, {"cat", "kæt"}, {"bird", "bɜrd"},
        {"fish", "fɪʃ"}, {"welcome", "ˈwɛlkəm"},
        {"goodbye", "ɡʊdˈbaɪ"}, {"tomorrow", "təˈmɑroʊ"},
        {"yesterday", "ˈjɛstərdeɪ"}, {"india", "ˈɪndiə"},
        {"english", "ˈɪŋɡlɪʃ"}, {"hindi", "ˈhɪndi"},
        {"marathi", "məˈrɑti"}, {"exam", "ɪɡˈzæm"},
        {"library", "ˈlaɪbrɛri"}, {"journey", "ˈdʒɜrni"},
        {"delicious", "dɪˈlɪʃəs"}, {"dangerous", "ˈdeɪndʒərəs"},
        {"purple", "ˈpɜrpəl"}, {"angry", "ˈæŋɡri"},
        {"star", "stɑr"}, {"table", "ˈteɪbəl"},
        {"king", "kɪŋ"}, {"queen", "kwin"},
        {"nature", "ˈneɪtʃər"}, {"problem", "ˈprɑbləm"},
        {"example", "ɪɡˈzæmpəl"}, {"sentence", "ˈsɛntəns"},
        {"calendar", "ˈkælɪndər"}, {"gift", "ɡɪft"},
        {"game", "ɡeɪm"}, {"news", "nuz"},
        {"idea", "aɪˈdiə"}, {"job", "dʒɑb"},
        {"rich", "rɪtʃ"}, {"poor", "pʊr"},
        {"often", "ˈɔfən"}, {"before", "bɪˈfɔr"},
        {"after", "ˈæftər"}, {"again", "əˈɡɛn"},
        {"together", "təˈɡɛðər"},
        {"family", "ˈfæməli"}, {"mother", "ˈmʌðər"},
        {"father", "ˈfɑðər"}, {"sister", "ˈsɪstər"},
        {"brother", "ˈbrʌðər"}, {"elephant", "ˈɛləfənt"},
        {"tiger", "ˈtaɪɡər"}, {"monkey", "ˈmʌŋki"},
        {"river", "ˈrɪvər"}, {"mountain", "ˈmaʊntən"},
        {"winter", "ˈwɪntər"}, {"summer", "ˈsʌmər"},
        {"coffee", "ˈkɔfi"}, {"mango", "ˈmæŋɡoʊ"},
        {"tea", "ti"}, {"brave", "breɪv"},
        {"honest", "ˈɑnəst"}, {"clever", "ˈklɛvər"},
        {"polite", "pəˈlaɪt"}, {"fare", "fɛr"},
        {"receipt", "rɪˈsit"}, {"patient", "ˈpeɪʃənt"},
        {"temple", "ˈtɛmpəl"}, {"desert", "ˈdɛzərt"},
        {"valley", "ˈvæli"}, {"lemon", "ˈlɛmən"},
        {"grape", "ɡreɪp"},
    };
    return table;
}
// One stored example sentence per common headword, in all three
// languages. Sentences are hand-written, not generated.
const QHash<QString, QStringList>& exampleTable() {
    static const QHash<QString, QStringList> table = {
        {"friend", {"My friend is here.", "मेरा दोस्त यहाँ है।",
                    "माझा मित्र इथे आहे.", "mera dost yahaan hai"}},
        {"water", {"I want water.", "मुझे पानी चाहिए।",
                   "मला पाणी हवं आहे.", "mujhe paani chaahiye"}},
        {"school", {"The school is near.", "विद्यालय पास है।",
                    "शाळा जवळ आहे.", "vidyaalay paas hai"}},
        {"book", {"This book is good.", "यह किताब अच्छी है।",
                  "हे पुस्तक चांगलं आहे.", "yah kitaab achhi hai"}},
        {"teacher", {"The teacher is here.", "शिक्षक यहाँ हैं।",
                     "शिक्षक इथे आहेत.", "shikshak yahaan hain"}},
        {"doctor", {"I need a doctor.", "मुझे डॉक्टर चाहिए।",
                    "मला डॉक्टर हवा आहे.", "mujhe doctor chaahiye"}},
        {"market", {"The market is far.", "बाज़ार दूर है।",
                    "बाजार दूर आहे.", "baazaar door hai"}},
        {"rain", {"Rain is coming.", "बारिश आ रही है।",
                  "पाऊस येत आहे.", "baarish aa rahi hai"}},
        {"home", {"I am at home.", "मैं घर पर हूँ।",
                  "मी घरी आहे.", "main ghar par hoon"}},
        {"food", {"The food is delicious.", "खाना स्वादिष्ट है।",
                  "जेवण चविष्ट आहे.", "khaana svaadisht hai"}},
        {"time", {"What time is it?", "कितने बजे हैं?",
                  "किती वाजले आहेत?", "kitne baje hain"}},
        {"morning", {"Good morning, friend.", "सुप्रभात, दोस्त।",
                     "सुप्रभात, मित्रा.", "suprabhaat, dost"}},
        {"exam", {"The exam is tomorrow.", "परीक्षा कल है।",
                  "परीक्षा उद्या आहे.", "pareeksha kal hai"}},
        {"train", {"The train is late.", "रेलगाड़ी देर से है।",
                   "रेल्वे उशिरा आहे.", "relgaadi der se hai"}},
        {"happy", {"I am happy today.", "मैं आज खुश हूँ।",
                   "मी आज आनंदी आहे.", "main aaj khush hoon"}},
        {"language", {"Hindi is a language.", "हिंदी एक भाषा है।",
                      "हिंदी ही एक भाषा आहे.", "hindi ek bhaasha hai"}},
        {"village", {"My village is small.", "मेरा गाँव छोटा है।",
                     "माझं गाव लहान आहे.", "mera gaanv chhota hai"}},
        {"mother", {"Mother is at home.", "माँ घर पर हैं।",
                    "आई घरी आहे.", "maan ghar par hain"}},
        {"price", {"How much does it cost?",
                   "इसकी कीमत कितनी है?", "याची किंमत किती आहे?",
                   "iski keemat kitni hai"}},
        {"journey", {"Happy journey!", "यात्रा मंगलमय हो!",
                     "प्रवास सुखाचा हो!", "yaatraa mangalmay ho"}},
        {"star", {"The star is bright.", "तारा चमकदार है।",
                  "तारा तेजस्वी आहे.", "taaraa chamakdaar hai"}},
        {"king", {"The king is kind.", "राजा दयालु है।",
                  "राजा दयाळू आहे.", "raajaa dayaalu hai"}},
        {"nature", {"Nature is beautiful.", "प्रकृति सुंदर है।",
                    "निसर्ग सुंदर आहे.", "prakriti sundar hai"}},
        {"problem", {"This problem is difficult.",
                     "यह समस्या कठिन है।",
                     "ही अडचण कठीण आहे.",
                     "yah samasyaa kathin hai"}},
        {"news", {"The news is good.", "समाचार अच्छा है।",
                  "बातमी चांगली आहे.", "samaachaar achha hai"}},
        {"gift", {"This gift is for you.", "यह उपहार आपके लिए है।",
                  "ही भेट तुमच्यासाठी आहे.",
                  "yah uphaar aapke liye hai"}},
        {"game", {"The game is today.", "खेल आज है।",
                  "खेळ आज आहे.", "khel aaj hai"}},
        {"angry", {"I am not angry.", "मैं गुस्सा नहीं हूँ।",
                   "मी रागावलेला नाही.", "mee gussaa nahin hoon"}},
        {"father", {"Father is at home.", "पिता घर पर हैं।",
                    "वडील घरी आहेत.", "pita ghar par hain"}},
        {"sister", {"My sister is happy.", "मेरी बहन खुश है।",
                    "माझी बहीण आनंदी आहे.",
                    "meri bahan khush hai"}},
        {"tea", {"I want tea.", "मुझे चाय चाहिए।",
                 "मला चहा हवा आहे.", "mujhe chaay chaahiye"}},
        {"mango", {"The mango is sweet.", "आम मीठा है।",
                   "आंबा गोड आहे.", "aam meetha hai"}},
        {"elephant", {"The elephant is big.", "हाथी बड़ा है।",
                      "हत्ती मोठा आहे.", "haathi bada hai"}},
        {"tiger", {"The tiger is in the forest.",
                   "बाघ जंगल में है।", "वाघ वनात आहे.",
                   "baagh jangal mein hai"}},
        {"river", {"The river is long.", "नदी लंबी है।",
                   "नदी लांब आहे.", "nadi lambi hai"}},
        {"mountain", {"The mountain is high.", "पहाड़ ऊँचा है।",
                      "डोंगर उंच आहे.", "pahaad ooncha hai"}},
        {"winter", {"Winter is cold.", "सर्दी ठंडी होती है।",
                    "हिवाळा थंड असतो.", "sardi thandi hoti hai"}},
        {"library", {"The library is quiet.",
                     "पुस्तकालय शांत है।", "ग्रंथालय शांत आहे.",
                     "pustakaalay shaant hai"}},
        {"money", {"Money is important.", "पैसा महत्वपूर्ण है।",
                   "पैसा महत्त्वाचा आहे.",
                   "paisa mahatvapoorn hai"}},
        {"city", {"The city is big.", "शहर बड़ा है।",
                  "शहर मोठं आहे.", "shahar bada hai"}},
    };
    return table;
}
// Stored verb forms for common verbs (base, past, participle,
// -ing, third person). Only listed verbs return anything; the
// Hindi/Marathi gloss is the dictionary entry for the base.
const QHash<QString, QStringList>& verbTable() {
    static const QHash<QString, QStringList> table = {
        {"go", {"went", "gone", "going", "goes"}},
        {"come", {"came", "come", "coming", "comes"}},
        {"eat", {"ate", "eaten", "eating", "eats"}},
        {"drink", {"drank", "drunk", "drinking", "drinks"}},
        {"read", {"read", "read", "reading", "reads"}},
        {"write", {"wrote", "written", "writing", "writes"}},
        {"speak", {"spoke", "spoken", "speaking", "speaks"}},
        {"hear", {"heard", "heard", "hearing", "hears"}},
        {"see", {"saw", "seen", "seeing", "sees"}},
        {"run", {"ran", "run", "running", "runs"}},
        {"walk", {"walked", "walked", "walking", "walks"}},
        {"sleep", {"slept", "slept", "sleeping", "sleeps"}},
        {"give", {"gave", "given", "giving", "gives"}},
        {"take", {"took", "taken", "taking", "takes"}},
        {"buy", {"bought", "bought", "buying", "buys"}},
        {"sell", {"sold", "sold", "selling", "sells"}},
        {"teach", {"taught", "taught", "teaching", "teaches"}},
        {"learn", {"learned", "learned", "learning", "learns"}},
        {"think", {"thought", "thought", "thinking", "thinks"}},
        {"bring", {"brought", "brought", "bringing", "brings"}},
        {"begin", {"began", "begun", "beginning", "begins"}},
        {"meet", {"met", "met", "meeting", "meets"}},
        {"send", {"sent", "sent", "sending", "sends"}},
        {"pay", {"paid", "paid", "paying", "pays"}},
        {"choose", {"chose", "chosen", "choosing", "chooses"}},
        {"feel", {"felt", "felt", "feeling", "feels"}},
        {"say", {"said", "said", "saying", "says"}},
        {"make", {"made", "made", "making", "makes"}},
        {"know", {"knew", "known", "knowing", "knows"}},
        {"work", {"worked", "worked", "working", "works"}},
        {"play", {"played", "played", "playing", "plays"}},
        {"help", {"helped", "helped", "helping", "helps"}},
        {"wait", {"waited", "waited", "waiting", "waits"}},
        {"listen", {"listened", "listened", "listening", "listens"}},
        {"love", {"loved", "loved", "loving", "loves"}},
        {"like", {"liked", "liked", "liking", "likes"}},
        {"want", {"wanted", "wanted", "wanting", "wants"}},
        {"need", {"needed", "needed", "needing", "needs"}},
        {"do", {"did", "done", "doing", "does"}},
        {"have", {"had", "had", "having", "has"}},
        {"arrive", {"arrived", "arrived", "arriving", "arrives"}},
        {"leave", {"left", "left", "leaving", "leaves"}},
        {"return", {"returned", "returned", "returning", "returns"}},
        {"call", {"called", "called", "calling", "calls"}},
        {"receive", {"received", "received", "receiving", "receives"}},
        {"try", {"tried", "tried", "trying", "tries"}},
        {"happen", {"happened", "happened", "happening", "happens"}},
        {"become", {"became", "become", "becoming", "becomes"}},
        {"cook", {"cooked", "cooked", "cooking", "cooks"}},
        {"wash", {"washed", "washed", "washing", "washes"}},
        {"drive", {"drove", "driven", "driving", "drives"}},
        {"fly", {"flew", "flown", "flying", "flies"}},
        {"swim", {"swam", "swum", "swimming", "swims"}},
        {"dance", {"danced", "danced", "dancing", "dances"}},
        {"sing", {"sang", "sung", "singing", "sings"}},
        {"laugh", {"laughed", "laughed", "laughing", "laughs"}},
        {"cry", {"cried", "cried", "crying", "cries"}},
        {"smile", {"smiled", "smiled", "smiling", "smiles"}},
        {"push", {"pushed", "pushed", "pushing", "pushes"}},
        {"pull", {"pulled", "pulled", "pulling", "pulls"}},
        {"throw", {"threw", "thrown", "throwing", "throws"}},
        {"catch", {"caught", "caught", "catching", "catches"}},
        {"cut", {"cut", "cut", "cutting", "cuts"}},
        {"break", {"broke", "broken", "breaking", "breaks"}},
        {"wear", {"wore", "worn", "wearing", "wears"}},
        {"carry", {"carried", "carried", "carrying", "carries"}},
        {"show", {"showed", "shown", "showing", "shows"}},
        {"ask", {"asked", "asked", "asking", "asks"}},
        {"remember", {"remembered", "remembered", "remembering",
                      "remembers"}},
        {"forget", {"forgot", "forgotten", "forgetting", "forgets"}},
        {"understand", {"understood", "understood", "understanding",
                        "understands"}},
        {"stop", {"stopped", "stopped", "stopping", "stops"}},
        {"start", {"started", "started", "starting", "starts"}},
        {"finish", {"finished", "finished", "finishing", "finishes"}},
        {"sit", {"sat", "sat", "sitting", "sits"}},
        {"stand", {"stood", "stood", "standing", "stands"}},
        {"hate", {"hated", "hated", "hating", "hates"}},
        {"talk", {"talked", "talked", "talking", "talks"}},
        {"close", {"closed", "closed", "closing", "closes"}},
    };
    return table;
}
// Stored comparative/superlative for common adjectives,
// irregulars included (good/better/best, far/farther/farthest).
const QHash<QString, QStringList>& adjectiveTable() {
    static const QHash<QString, QStringList> table = {
        {"good", {"better", "best"}},
        {"bad", {"worse", "worst"}},
        {"big", {"bigger", "biggest"}},
        {"small", {"smaller", "smallest"}},
        {"happy", {"happier", "happiest"}},
        {"easy", {"easier", "easiest"}},
        {"fast", {"faster", "fastest"}},
        {"slow", {"slower", "slowest"}},
        {"hot", {"hotter", "hottest"}},
        {"cold", {"colder", "coldest"}},
        {"new", {"newer", "newest"}},
        {"old", {"older", "oldest"}},
        {"young", {"younger", "youngest"}},
        {"strong", {"stronger", "strongest"}},
        {"weak", {"weaker", "weakest"}},
        {"cheap", {"cheaper", "cheapest"}},
        {"near", {"nearer", "nearest"}},
        {"far", {"farther", "farthest"}},
        {"beautiful", {"more beautiful", "most beautiful"}},
        {"important", {"more important", "most important"}},
        {"difficult", {"more difficult", "most difficult"}},
        {"expensive", {"more expensive", "most expensive"}},
        {"long", {"longer", "longest"}},
        {"short", {"shorter", "shortest"}},
        {"high", {"higher", "highest"}},
        {"low", {"lower", "lowest"}},
        {"wide", {"wider", "widest"}},
        {"narrow", {"narrower", "narrowest"}},
        {"thick", {"thicker", "thickest"}},
        {"thin", {"thinner", "thinnest"}},
        {"soft", {"softer", "softest"}},
        {"hard", {"harder", "hardest"}},
        {"rich", {"richer", "richest"}},
        {"poor", {"poorer", "poorest"}},
        {"bright", {"brighter", "brightest"}},
        {"dark", {"darker", "darkest"}},
        {"quiet", {"quieter", "quietest"}},
        {"loud", {"louder", "loudest"}},
        {"safe", {"safer", "safest"}},
        {"clean", {"cleaner", "cleanest"}},
        {"dirty", {"dirtier", "dirtiest"}},
        {"warm", {"warmer", "warmest"}},
        {"cool", {"cooler", "coolest"}},
        {"dry", {"drier", "driest"}},
        {"wet", {"wetter", "wettest"}},
        {"heavy", {"heavier", "heaviest"}},
        {"light", {"lighter", "lightest"}},
        {"early", {"earlier", "earliest"}},
        {"late", {"later", "latest"}},
        {"brave", {"braver", "bravest"}},
        {"clever", {"more clever", "most clever"}},
        {"honest", {"more honest", "most honest"}},
        {"polite", {"more polite", "most polite"}},
        {"kind", {"kinder", "kindest"}},
        {"full", {"fuller", "fullest"}},
        {"empty", {"emptier", "emptiest"}},
        {"busy", {"busier", "busiest"}},
        {"delicious", {"more delicious", "most delicious"}},
        {"dangerous", {"more dangerous", "most dangerous"}},
    };
    return table;
}
// Stored antonym pairs: both words are dictionary entries and
// the gloss shown is the antonym's own stored gloss. Pairs are
// hand-listed, never derived by prefixing un-/in-.
const QVector<QPair<QString, QString>>& antonymPairs() {
    static const QVector<QPair<QString, QString>> pairs = {
        {"good", "bad"}, {"big", "small"}, {"hot", "cold"},
        {"new", "old"}, {"fast", "slow"}, {"happy", "sad"},
        {"open", "closed"}, {"right", "wrong"},
        {"true", "false"}, {"clean", "dirty"},
        {"cheap", "expensive"}, {"near", "far"},
        {"up", "down"}, {"inside", "outside"},
        {"front", "behind"}, {"early", "late"},
        {"young", "old"}, {"strong", "weak"},
        {"easy", "difficult"}, {"rich", "poor"},
        {"soft", "hard"}, {"long", "short"},
        {"high", "low"}, {"wide", "narrow"},
        {"thick", "thin"}, {"dry", "wet"},
        {"bright", "dark"}, {"quiet", "loud"},
        {"safe", "dangerous"}, {"sick", "healthy"},
        {"empty", "full"}, {"heavy", "light"},
        {"before", "after"}, {"first", "last"},
        {"more", "less"}, {"always", "never"},
        {"day", "night"}, {"morning", "evening"},
        {"push", "pull"}, {"buy", "sell"},
        {"give", "take"}, {"come", "go"},
        {"laugh", "cry"}, {"sit", "stand"},
        {"start", "finish"}, {"love", "hate"},
        {"question", "answer"}, {"wake up", "sleep"},
        {"north", "south"}, {"east", "west"},
        {"polite", "rude"},
    };
    return pairs;
}
// Stored synonym groups (near-synonyms, hand-listed; every
// member is a dictionary entry with its own gloss). Distinct
// from alternativesFor, which only finds identical glosses.
const QVector<QStringList>& synonymGroups() {
    static const QVector<QStringList> groups = {
        {"big", "large"}, {"fast", "quick"},
        {"happy", "glad"}, {"road", "street"},
        {"shop", "store"}, {"speak", "talk"},
        {"begin", "start"}, {"colour", "color"},
        {"hello", "hi"}, {"house", "home"},
        {"clever", "smart"}, {"sick", "ill"},
        {"price", "cost"}, {"free", "free of charge"},
        {"thanks", "thank you"},
    };
    return groups;
}
// Did-you-mean candidates for one unknown core word (no edge
// punctuation). Only forms the dictionary actually contains are
// offered, best first, at most 3. Guards against noise: words
// under 4 characters get nothing (so the article "the" is never
// "corrected" to "she"), the first letter must match (or be the
// transposed pair), and the distance cap is 1 up to 5 characters,
// 2 beyond. A phrase typed as one compound word ("thankyou")
// matches at distance 0. Romanised hi/mr input matches romanised
// forms so the fix can be dropped back into the text as typed;
// Devanagari input matches Devanagari forms.
QVariantList correctionsFor(const QString& core, const QString& lang) {
    QVariantList out;
    const QString w = core.trimmed().toLower();
    if (w.size() < 4 || indexFor(lang).contains(w)) return out;
    bool ascii = true;
    for (QChar c : w) if (c.unicode() >= 128) ascii = false;
    const int maxDist = w.size() <= 5 ? 1 : 2;
    struct Cand { int dist, lenDiff, order; QString word, gloss, roman; };
    QVector<Cand> cands;
    QSet<QString> seen;
    const auto& list = entries();
    for (int i = 0; i < list.size(); ++i) {
        const Entry& e = list[i];
        const QString form = (lang != QStringLiteral("en") && ascii)
            ? romanOf(e, lang) : field(e, lang);
        const QString f = form.toLower();
        if (f.isEmpty() || seen.contains(f)) continue;
        QString flat = f;
        flat.remove(QLatin1Char(' '));
        const bool compound = flat == w && f.contains(QLatin1Char(' '));
        if (f.contains(QLatin1Char(' ')) && !compound) continue;
        const int dist = compound ? 0 : editDistance(w, f, maxDist);
        if (dist > maxDist) continue;
        if (!compound && f[0] != w[0]
            && !(w.size() > 1 && f.size() > 1 && f[0] == w[1]
                 && f[1] == w[0]))
            continue;
        seen.insert(f);
        cands << Cand{dist, int(qAbs(f.size() - w.size())), i, f,
                      lang == QStringLiteral("en") ? e.hi : e.en,
                      romanOf(e, lang == QStringLiteral("en")
                                   ? QStringLiteral("hi") : lang)};
    }
    std::sort(cands.begin(), cands.end(),
              [](const Cand& a, const Cand& b) {
                  if (a.dist != b.dist) return a.dist < b.dist;
                  if (a.lenDiff != b.lenDiff) return a.lenDiff < b.lenDiff;
                  return a.order < b.order;
              });
    for (const Cand& c : cands) {
        out << QVariantMap{{QStringLiteral("word"), c.word},
            {QStringLiteral("gloss"), c.gloss},
            {QStringLiteral("roman"), c.roman},
            {QStringLiteral("distance"), c.dist}};
        if (out.size() >= 3) break;
    }
    return out;
}
} // namespace

// Security batch806: is this clipboard payload marked concealed
// by its source? Password managers attach
// application/x-kde-passwordManagerHint to a copied secret so
// clipboard consumers do not store it; org.nspasteboard
// Concealed/Transient types carry the same meaning, and
// application/x-vision-concealed is the first-party marker
// (Wi-Fi PSK / verification-code copies). Clipboard watch
// ingested clip->text() regardless: QML loads it as the
// source, run() can send it to the online translation
// service, and the history timer persists it in QSettings.
// Judged on the format list alone, case-insensibly (same set
// as the shell consumer, batch616): a false positive only
// skips auto-loading one copy; explicit Paste stays the
// user's own action and is untouched.
bool clipboardConcealed(const QMimeData* mime) {
    if (!mime) return false;
    for (const QString& f : mime->formats()) {
        const QString lf = f.toLower();
        if (lf.contains(QStringLiteral("passwordmanagerhint"))
            || lf.contains(QStringLiteral("concealedtype"))
            || lf.contains(QStringLiteral("transienttype"))
            || lf == QStringLiteral("application/x-vision-concealed"))
            return true;
    }
    return false;
}
// Watch seed: never retain a concealed secret just to dedupe.
QString clipboardWatchSeed() {
    QClipboard* clip = QGuiApplication::clipboard();
    if (!clip || clipboardConcealed(clip->mimeData()))
        return QString();
    return clip->text();
}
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
                {QStringLiteral("to"), o.value("to").toString()},
                // 0 for entries saved before timestamps existed
                {QStringLiteral("at"),
                 qint64(o.value("at").toDouble())}};
        }
        return out;
    };
    m_history = load(QStringLiteral("history"));
    m_favourites = load(QStringLiteral("favourites"));
    const QString savedFrom = st.value(QStringLiteral("fromLang")).toString();
    const QString savedTo = st.value(QStringLiteral("toLang")).toString();
    if (GlassLanguages::validPair(savedFrom, savedTo)) {
        m_savedFrom = savedFrom;
        m_savedTo = savedTo;
    }
    QJsonDocument pairsDoc = QJsonDocument::fromJson(
        st.value(QStringLiteral("recentPairs")).toString().toUtf8());
    for (const QJsonValue& v : pairsDoc.array()) {
        QJsonObject o = v.toObject();
        const QString f = o.value("from").toString();
        const QString t = o.value("to").toString();
        if (GlassLanguages::validPair(f, t)
            && m_recentPairs.size() < 5)
            m_recentPairs << QVariantMap{{QStringLiteral("from"), f},
                                         {QStringLiteral("to"), t}};
    }
    QJsonDocument glossDoc = QJsonDocument::fromJson(
        st.value(QStringLiteral("glossary")).toString().toUtf8());
    for (const QJsonValue& v : glossDoc.array()) {
        QJsonObject o = v.toObject();
        const QString en = o.value("en").toString();
        const QString hi = o.value("hi").toString();
        if (en.isEmpty() || (hi.isEmpty()
                             && o.value("mr").toString().isEmpty()))
            continue;
        m_glossary << QVariantMap{
            {QStringLiteral("en"), en},
            {QStringLiteral("hi"), hi.isEmpty()
                 ? o.value("mr").toString() : hi},
            {QStringLiteral("roman"), o.value("roman").toString()},
            {QStringLiteral("mr"), o.value("mr").toString().isEmpty()
                 ? hi : o.value("mr").toString()},
            {QStringLiteral("mrRoman"),
             o.value("mrRoman").toString().isEmpty()
                 ? o.value("roman").toString()
                 : o.value("mrRoman").toString()},
            {QStringLiteral("at"), qint64(o.value("at").toDouble())}};
    }
    m_flashcards = QJsonDocument::fromJson(
        st.value(QStringLiteral("flashcards")).toString().toUtf8())
                       .object().toVariantMap();
    m_flashStreak = st.value(QStringLiteral("flashStreak")).toInt();
    m_flashBestStreak =
        st.value(QStringLiteral("flashBestStreak")).toInt();
    m_flashLastDay =
        st.value(QStringLiteral("flashLastDay")).toString();
    m_clipboardWatch = st.value(QStringLiteral("clipboardWatch"))
                           .toBool();
    m_paneFontSize = qBound(14,
        st.value(QStringLiteral("paneFontSize"), 20).toInt(), 28);
    if (QClipboard* clip = QGuiApplication::clipboard()) {
        m_lastClipboard = clipboardWatchSeed();
        connect(clip, &QClipboard::dataChanged, this, [this] {
            if (!m_clipboardWatch) return;
            QClipboard* c = QGuiApplication::clipboard();
            if (!c || clipboardConcealed(c->mimeData())) return;
            const QString text = c->text();
            if (text.trimmed().isEmpty() || text == m_lastCopied
                || text == m_lastClipboard)
                return;
            m_lastClipboard = text;
            emit clipboardTextChanged(text);
        });
    }
}
TranslateBackend::~TranslateBackend() {
    if (m_speech && m_speech->state() != QProcess::NotRunning) {
        m_speech->kill();
        m_speech->waitForFinished(500);
    }
    if (m_ocr && m_ocr->state() != QProcess::NotRunning) {
        m_ocr->kill();
        m_ocr->waitForFinished(500);
    }
    if (m_dictation && m_dictation->state() != QProcess::NotRunning) {
        m_dictation->kill();
        m_dictation->waitForFinished(500);
    }
    if (!m_dictationWav.isEmpty()) QFile::remove(m_dictationWav);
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
            o["at"] = double(m.value("at").toLongLong());
            arr << o;
        }
        st.setValue(key, QString::fromUtf8(
            QJsonDocument(arr).toJson(QJsonDocument::Compact)));
    };
    dump(QStringLiteral("history"), m_history);
    dump(QStringLiteral("favourites"), m_favourites);
    st.setValue(QStringLiteral("fromLang"), m_savedFrom);
    st.setValue(QStringLiteral("toLang"), m_savedTo);
    QJsonArray pairs;
    for (const QVariant& v : m_recentPairs) {
        QVariantMap m = v.toMap(); QJsonObject o;
        o["from"] = m.value("from").toString();
        o["to"] = m.value("to").toString();
        pairs << o;
    }
    st.setValue(QStringLiteral("recentPairs"), QString::fromUtf8(
        QJsonDocument(pairs).toJson(QJsonDocument::Compact)));
    QJsonArray gloss;
    for (const QVariant& v : m_glossary) {
        QVariantMap m = v.toMap(); QJsonObject o;
        o["en"] = m.value("en").toString();
        o["hi"] = m.value("hi").toString();
        o["roman"] = m.value("roman").toString();
        o["mr"] = m.value("mr").toString();
        o["mrRoman"] = m.value("mrRoman").toString();
        o["at"] = double(m.value("at").toLongLong());
        gloss << o;
    }
    st.setValue(QStringLiteral("glossary"), QString::fromUtf8(
        QJsonDocument(gloss).toJson(QJsonDocument::Compact)));
    st.setValue(QStringLiteral("flashcards"), QString::fromUtf8(
        QJsonDocument(QJsonObject::fromVariantMap(m_flashcards))
            .toJson(QJsonDocument::Compact)));
    st.setValue(QStringLiteral("flashStreak"), m_flashStreak);
    st.setValue(QStringLiteral("flashBestStreak"),
                m_flashBestStreak);
    st.setValue(QStringLiteral("flashLastDay"), m_flashLastDay);
    st.setValue(QStringLiteral("clipboardWatch"), m_clipboardWatch);
    st.setValue(QStringLiteral("paneFontSize"), m_paneFontSize);
}
int TranslateBackend::entryCount() const { return int(entries().size()); }
int TranslateBackend::phraseCount() const {
    int n = 0;
    for (const Entry& e : entries()) if (e.en.contains(QLatin1Char(' '))) ++n;
    return n;
}
QVariant TranslateBackend::translateEx(const QString& text, const QString& from,
                                       const QString& to) const {
    // Line breaks survive translation: each line is looked up
    // on its own and the results rejoin with the same breaks,
    // so a pasted paragraph keeps its shape.
    if (text.contains(QLatin1Char('\n'))) {
        QStringList results, romans, sourceRomans, unknown;
        QVariantList words, numberWords;
        int known = 0, total = 0, derived = 0;
        for (const QString& line : text.split(QLatin1Char('\n'))) {
            const QVariantMap r =
                translateEx(line, from, to).toMap();
            results << r.value("result").toString();
            romans << r.value("roman").toString();
            sourceRomans << r.value("sourceRoman").toString();
            unknown += r.value("unknown").toStringList();
            words += r.value("words").toList();
            numberWords += r.value("numberWords").toList();
            known += r.value("known").toInt();
            total += r.value("total").toInt();
            derived += r.value("derived").toInt();
        }
        return QVariant(QVariantMap{
            {QStringLiteral("result"), results.join(QLatin1Char('\n'))},
            {QStringLiteral("roman"), romans.join(QLatin1Char('\n'))},
            {QStringLiteral("sourceRoman"),
             sourceRomans.join(QLatin1Char('\n'))},
            {QStringLiteral("numberWords"), numberWords},
            {QStringLiteral("known"), known},
            {QStringLiteral("total"), total},
            {QStringLiteral("derived"), derived},
            {QStringLiteral("words"), words},
            {QStringLiteral("unknown"), unknown}});
    }
    QString prepared = from == QStringLiteral("en")
        ? expandContractions(text.trimmed()) : text.trimmed();
    if (from != QStringLiteral("en")) {
        // A danda glued to the next word (नमस्ते।दोस्त) is still a
        // sentence break: split it out so both words can match.
        prepared.replace(QStringLiteral("।"),
                         QStringLiteral(" । "));
        prepared.replace(QStringLiteral("॥"),
                         QStringLiteral(" ॥ "));
    }
    QStringList tokens = prepared.split(
        QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    const QHash<QString, int>& idx = indexFor(from);
    // User glossary, keyed like the dictionary (source field plus
    // romanised form); checked before the bundled dictionary at
    // every phrase length, so a personal entry always wins.
    QHash<QString, QVariantMap> glossIdx;
    for (const QVariant& v : m_glossary) {
        const QVariantMap g = v.toMap();
        const QString key = (from == QStringLiteral("hi")
                                 ? g.value("hi").toString()
                             : from == QStringLiteral("mr")
                                 ? g.value("mr").toString()
                                 : g.value("en").toString())
                                .toLower();
        if (!key.isEmpty() && !glossIdx.contains(key))
            glossIdx.insert(key, g);
        if (from != QStringLiteral("en")) {
            const QString r = (from == QStringLiteral("mr")
                                   ? g.value("mrRoman").toString()
                                   : g.value("roman").toString())
                                  .toLower();
            if (!r.isEmpty() && !glossIdx.contains(r))
                glossIdx.insert(r, g);
        }
    }
    QStringList out, romanOut, sourceRomanOut, unknown;
    QVariantList words, numberWords;
    int known = 0, total = 0, derived = 0;
    bool sentenceStart = true; // capitalise English sentence starts
    static const QRegularExpression trail(
        QStringLiteral("[.,!?;:\"'।॥”’]+$"));
    static const QRegularExpression lead(
        QStringLiteral("^[\"'(“‘«]+"));
    for (int i = 0; i < tokens.size();) {
        // Greedy longest phrase (up to 6 words: "can you help
        // me" is five), punctuation stripped
        // from the edges of the span and re-attached afterwards.
        bool matched = false;
        for (int len = qMin(6, int(tokens.size()) - i); len >= 1; --len) {
            QString span = tokens.mid(i, len).join(QLatin1Char(' '));
            QString core = span;
            core.remove(lead); core.remove(trail);
            auto git = glossIdx.constFind(core.toLower());
            if (git != glossIdx.constEnd()) {
                const QVariantMap g = git.value();
                QString target = to == QStringLiteral("hi")
                    ? g.value("hi").toString()
                    : to == QStringLiteral("mr")
                        ? g.value("mr").toString()
                        : g.value("en").toString();
                if (to == QStringLiteral("en") && isAllCaps(core))
                    target = target.toUpper(); // HELLO stays loud
                else if (to == QStringLiteral("en") && sentenceStart
                    && !target.isEmpty())
                    target[0] = target[0].toUpper();
                const qsizetype coreAt = span.indexOf(core);
                QString prefix = coreAt > 0 ? span.left(coreAt)
                                            : QString();
                QString suffix = span.mid(coreAt + core.size());
                out << prefix + target + suffix;
                const QString r = to == QStringLiteral("hi")
                    ? g.value("roman").toString()
                    : to == QStringLiteral("mr")
                        ? g.value("mrRoman").toString() : QString();
                if (!r.isEmpty()) romanOut << r;
                const QString sr = from == QStringLiteral("hi")
                    ? g.value("roman").toString()
                    : from == QStringLiteral("mr")
                        ? g.value("mrRoman").toString() : QString();
                if (!sr.isEmpty()) sourceRomanOut << sr;
                words << QVariantMap{{QStringLiteral("source"), span},
                    {QStringLiteral("target"), prefix + target + suffix},
                    {QStringLiteral("roman"), r},
                    {QStringLiteral("known"), true},
                    {QStringLiteral("sourceRoman"), sr},
                    {QStringLiteral("derived"), false},
                    {QStringLiteral("custom"), true},
                    {QStringLiteral("ipa"), from == QStringLiteral("en")
                         ? ipaTable().value(core.toLower())
                         : QString()},
                    {QStringLiteral("alternatives"),
                     alternativesFor(core, from)}};
                sentenceStart = suffix.contains(
                    QRegularExpression(QStringLiteral("[.!?।]")));
                ++known; ++total; i += len; matched = true; break;
            }
            const int hit = lookupFolded(idx, core.toLower());
            if (hit < 0) continue;
            const Entry& e = entries()[hit];
            QString target = field(e, to);
            if (to == QStringLiteral("en") && target == QStringLiteral("i"))
                target = QStringLiteral("I"); // pronoun, any position
            if (to == QStringLiteral("en") && isAllCaps(core))
                target = target.toUpper();
            else if (to == QStringLiteral("en") && sentenceStart
                && !target.isEmpty())
                target[0] = target[0].toUpper();
            const qsizetype coreAt = span.indexOf(core);
            QString prefix = coreAt > 0 ? span.left(coreAt) : QString();
            QString suffix = span.mid(coreAt + core.size());
            out << prefix + target + suffix;
            QString r = romanOf(e, to);
            if (!r.isEmpty()) romanOut << r;
            const QString sr = romanOf(e, from);
            if (!sr.isEmpty()) sourceRomanOut << sr;
            words << QVariantMap{{QStringLiteral("source"), span},
                {QStringLiteral("target"), prefix + target + suffix},
                {QStringLiteral("roman"), r}, {QStringLiteral("known"), true},
                {QStringLiteral("sourceRoman"), sr},
                {QStringLiteral("derived"), false},
                {QStringLiteral("custom"), false},
                {QStringLiteral("ipa"), from == QStringLiteral("en")
                     ? ipaTable().value(core.toLower()) : QString()},
                {QStringLiteral("alternatives"),
                 alternativesFor(core, from)}};
            sentenceStart = suffix.contains(
                QRegularExpression(QStringLiteral("[.!?।]")));
            ++known; ++total; i += len; matched = true; break;
        }
        if (matched) continue;
        QString raw = tokens[i++];
        if (isPunctOnly(raw)) {
            // Devanagari danda becomes a full stop in English
            // output; either way it ends the sentence, so the
            // next English word capitalises.
            QString punct = raw;
            if (to == QStringLiteral("en"))
                punct.replace(QStringLiteral("॥"),
                              QStringLiteral("."))
                     .replace(QStringLiteral("।"),
                              QStringLiteral("."));
            if (!out.isEmpty()) out.last() += punct;
            else out << punct;
            if (raw.contains(QRegularExpression(
                    QStringLiteral("[.!?।॥]"))))
                sentenceStart = true;
            continue;
        }
        // Numbers, times, dates, money and percents pass through
        // untouched and count as known ("5:30", "19/12/2026",
        // "₹500", "50%"). A plain integer also carries its
        // spoken form in the target language when the number
        // table honestly knows it (5 -> पाच / paach); the digit
        // in the result itself never changes.
        static const QRegularExpression numericToken(QStringLiteral(
            "^-?[₹$€£]?[0-9][0-9,]*([.:/-][0-9]+)*(%|[aA][mM]|[pP][mM])?$"));
        QString numCore = raw;
        numCore.remove(lead); numCore.remove(trail);
        numCore = asciiDigits(numCore);
        if (numericToken.match(numCore).hasMatch()) {
            const qsizetype coreAt = raw.indexOf(numCore);
            const QString prefix = coreAt > 0 ? raw.left(coreAt) : QString();
            const QString suffix = raw.mid(coreAt + numCore.size());
            QString digits = numCore;
            digits.remove(QLatin1Char(','));
            bool isInt = false;
            const qint64 value = digits.toLongLong(&isInt);
            // Spoken form for the richer numeric tokens too:
            // fraction, date, clock time, decimal, percent and
            // money compose from stored forms only; anything
            // the tables do not know stays digit-only.
            auto spokenFor = [&numCore, &digits, isInt, value](
                                 const QString& lang) {
                // Range "5-10": both ends through the table,
                // joined by the stored range word per language.
                static const QRegularExpression rangeRe(
                    QStringLiteral("^([0-9]+)-([0-9]+)$"));
                if (auto rm = rangeRe.match(numCore);
                    rm.hasMatch()) {
                    const QPair<QString, QString> joiner =
                        lang == QStringLiteral("hi")
                            ? qMakePair(QStringLiteral("से"),
                                        QStringLiteral("se"))
                        : lang == QStringLiteral("mr")
                            ? qMakePair(QStringLiteral("ते"),
                                        QStringLiteral("te"))
                            : qMakePair(QStringLiteral("to"),
                                        QString());
                    return joinForm(
                        joinForm(numberForm(
                                     rm.captured(1).toLongLong(),
                                     lang),
                                 joiner, lang),
                        numberForm(rm.captured(2).toLongLong(),
                                   lang),
                        lang);
                }
                QPair<QString, QString> f = fractionForm(numCore, lang);
                if (!f.first.isEmpty()) return f;
                f = dateForm(numCore, lang);
                if (!f.first.isEmpty()) return f;
                f = timeForm(numCore, lang);
                if (!f.first.isEmpty()) return f;
                f = decimalForm(numCore, lang);
                if (!f.first.isEmpty()) return f;
                if (numCore.endsWith(QLatin1Char('%'))) {
                    const QString inner =
                        digits.left(digits.size() - 1);
                    bool ok = false;
                    const qint64 v = inner.toLongLong(&ok);
                    const QPair<QString, QString> amount =
                        ok ? numberForm(v, lang)
                           : decimalForm(inner, lang);
                    return joinForm(amount,
                                    wordForm(QStringLiteral("percent"),
                                             lang),
                                    lang);
                }
                static const QHash<QChar, QString> currency = {
                    {QChar(0x20B9), QStringLiteral("rupee")},
                    {QLatin1Char('$'), QStringLiteral("dollar")},
                    {QChar(0x20AC), QStringLiteral("euro")},
                    {QChar(0x00A3), QStringLiteral("pound")}};
                if (!numCore.isEmpty()
                    && currency.contains(numCore[0])) {
                    const QString amount = digits.mid(1);
                    bool ok = false;
                    const qint64 v = amount.toLongLong(&ok);
                    if (ok)
                        return joinForm(
                            numberForm(v, lang),
                            wordForm(currency.value(numCore[0]), lang),
                            lang);
                    // ₹5.50 -> पाँच रुपये पचास पैसे: the minor
                    // unit is stored per currency (paise/cent),
                    // both halves must be in the number table.
                    static const QRegularExpression minorRe(
                        QStringLiteral("^([0-9]+)\\.([0-9]{2})$"));
                    const QRegularExpressionMatch mm =
                        minorRe.match(amount);
                    if (!mm.hasMatch())
                        return QPair<QString, QString>();
                    const QString minorEn =
                        numCore[0] == QChar(0x20B9)
                            ? QStringLiteral("paise")
                        : numCore[0] == QChar(0x00A3)
                            ? QStringLiteral("pence")
                            : QStringLiteral("cent");
                    const QPair<QString, QString> minor =
                        minorEn == QStringLiteral("paise")
                            ? (lang == QStringLiteral("hi")
                                   ? qMakePair(
                                         QStringLiteral("पैसे"),
                                         QStringLiteral("paise"))
                               : lang == QStringLiteral("mr")
                                   ? qMakePair(
                                         QStringLiteral("पैसे"),
                                         QStringLiteral("paise"))
                                   : qMakePair(minorEn, QString()))
                            : wordForm(minorEn, lang);
                    return joinForm(
                        joinForm(numberForm(
                                     mm.captured(1).toLongLong(),
                                     lang),
                                 wordForm(currency.value(
                                              numCore[0]),
                                          lang),
                                 lang),
                        joinForm(numberForm(
                                     mm.captured(2).toLongLong(),
                                     lang),
                                 minor, lang),
                        lang);
                }
                return isInt ? numberForm(value, lang)
                             : QPair<QString, QString>();
            };
            const QPair<QString, QString> form = spokenFor(to);
            const QPair<QString, QString> srcForm = spokenFor(from);
            out << raw;
            romanOut << (!form.second.isEmpty() ? form.second : raw);
            if (!srcForm.second.isEmpty()) sourceRomanOut << srcForm.second;
            if (!form.first.isEmpty())
                numberWords << QVariantMap{
                    {QStringLiteral("value"),
                     isInt ? QVariant(value) : QVariant(numCore)},
                    {QStringLiteral("word"), form.first},
                    {QStringLiteral("roman"), form.second}};
            words << QVariantMap{{QStringLiteral("source"), raw},
                {QStringLiteral("target"), raw},
                {QStringLiteral("roman"),
                 !form.second.isEmpty() ? form.second : raw},
                {QStringLiteral("sourceRoman"), srcForm.second},
                {QStringLiteral("numberWord"), form.first},
                {QStringLiteral("known"), true},
                {QStringLiteral("derived"), false}};
            sentenceStart = suffix.contains(
                QRegularExpression(QStringLiteral("[.!?।]")));
            (void)prefix;
            ++known; ++total; continue;
        }
        // Ordinal ("1st", "3rd") and attached-unit ("5kg",
        // "10km") tokens pass through known, with their spoken
        // form where the tables know it (ordinals 1-10).
        {
            QString core = raw;
            core.remove(lead); core.remove(trail);
            static const QRegularExpression ordinalToken(
                QStringLiteral("^([0-9]+)(st|nd|rd|th)$"),
                QRegularExpression::CaseInsensitiveOption);
            const QRegularExpressionMatch om =
                ordinalToken.match(asciiDigits(core));
            QPair<QString, QString> form, srcForm;
            bool passThrough = false;
            if (om.hasMatch()) {
                const qint64 v = om.captured(1).toLongLong();
                const QString suf = om.captured(2).toLower();
                const qint64 last2 = v % 100, last1 = v % 10;
                const QString want = (last2 >= 11 && last2 <= 13)
                    ? QStringLiteral("th")
                    : last1 == 1 ? QStringLiteral("st")
                    : last1 == 2 ? QStringLiteral("nd")
                    : last1 == 3 ? QStringLiteral("rd")
                                 : QStringLiteral("th");
                if (suf == want) {
                    passThrough = true;
                    form = ordinalForm(v, to);
                    srcForm = ordinalForm(v, from);
                }
            } else if (!unitForm(core, to).first.isEmpty()
                       || !unitForm(core, from).first.isEmpty()) {
                passThrough = true;
                form = unitForm(core, to);
                srcForm = unitForm(core, from);
            }
            if (passThrough) {
                const qsizetype coreAt = raw.indexOf(core);
                const QString suffix = raw.mid(coreAt + core.size());
                out << raw;
                romanOut << (!form.second.isEmpty() ? form.second
                                                    : raw);
                if (!srcForm.second.isEmpty())
                    sourceRomanOut << srcForm.second;
                if (!form.first.isEmpty())
                    numberWords << QVariantMap{
                        {QStringLiteral("value"), core},
                        {QStringLiteral("word"), form.first},
                        {QStringLiteral("roman"), form.second}};
                words << QVariantMap{{QStringLiteral("source"), raw},
                    {QStringLiteral("target"), raw},
                    {QStringLiteral("roman"),
                     !form.second.isEmpty() ? form.second : raw},
                    {QStringLiteral("sourceRoman"), srcForm.second},
                    {QStringLiteral("numberWord"), form.first},
                    {QStringLiteral("known"), true},
                    {QStringLiteral("derived"), false}};
                sentenceStart = suffix.contains(
                    QRegularExpression(QStringLiteral("[.!?।]")));
                ++known; ++total; continue;
            }
        }
        // Derived form of a known root (books, reading, slowly):
        // accept only a stem the dictionary contains, mark it
        // derived, and gloss it with the root — never invent an
        // inflected target.
        if (from == QStringLiteral("en")) {
            QString core = raw;
            core.remove(lead); core.remove(trail);
            const qsizetype coreAt = raw.indexOf(core);
            QString prefix = coreAt > 0 ? raw.left(coreAt) : QString();
            QString suffix = raw.mid(coreAt + core.size());
            bool stemMatched = false;
            QStringList candidates;
            const QString irregular =
                irregularForms().value(core.toLower());
            if (!irregular.isEmpty()) candidates << irregular;
            candidates += stemCandidates(core.toLower());
            for (const QString& stem : candidates) {
                auto sit = idx.constFind(stem);
                if (sit == idx.constEnd()) continue;
                const Entry& e = entries()[sit.value()];
                QString target = field(e, to);
                if (to == QStringLiteral("en")
                    && target == QStringLiteral("i"))
                    target = QStringLiteral("I");
                if (to == QStringLiteral("en") && sentenceStart
                    && !target.isEmpty())
                    target[0] = target[0].toUpper();
                out << prefix + target + suffix;
                QString r = romanOf(e, to);
                if (!r.isEmpty()) romanOut << r;
                const QString sr = romanOf(e, from);
                if (!sr.isEmpty()) sourceRomanOut << sr;
                words << QVariantMap{{QStringLiteral("source"), raw},
                    {QStringLiteral("target"), prefix + target + suffix},
                    {QStringLiteral("roman"), r},
                    {QStringLiteral("sourceRoman"), sr},
                    {QStringLiteral("known"), true},
                    {QStringLiteral("derived"), true},
                    {QStringLiteral("root"), stem}};
                sentenceStart = suffix.contains(
                    QRegularExpression(QStringLiteral("[.!?।]")));
                ++known; ++total; ++derived;
                stemMatched = true;
                break;
            }
            if (stemMatched) continue;
        }
        // Hyphenated compound whose parts are all known
        // ("good-morning", "well-known" if its parts were):
        // gloss each part, keep the hyphen. Any unknown part
        // leaves the whole token marked unknown below.
        {
            QString core = raw;
            core.remove(lead); core.remove(trail);
            if (core.contains(QLatin1Char('-'))) {
                const QStringList parts = core.split(QLatin1Char('-'));
                QStringList targets, romans, srcRomans;
                bool allKnown = parts.size() > 1;
                for (const QString& part : parts) {
                    auto pit = idx.constFind(part.toLower());
                    if (pit == idx.constEnd()) { allKnown = false; break; }
                    const Entry& e = entries()[pit.value()];
                    targets << field(e, to);
                    romans << romanOf(e, to);
                    srcRomans << romanOf(e, from);
                }
                if (allKnown) {
                    const qsizetype coreAt = raw.indexOf(core);
                    const QString prefix = coreAt > 0
                        ? raw.left(coreAt) : QString();
                    const QString suffix = raw.mid(coreAt + core.size());
                    const QString joined =
                        targets.join(QLatin1Char('-'));
                    out << prefix + joined + suffix;
                    const QString r = romans.join(QLatin1Char('-'))
                                          .remove(QRegularExpression(
                                              QStringLiteral("^-+|-+$")));
                    if (!r.isEmpty()) romanOut << r;
                    const QString sr = srcRomans.join(QLatin1Char('-'));
                    QString srBare = sr;
                    if (from != QStringLiteral("en")
                        && !srBare.remove(QLatin1Char('-')).isEmpty())
                        sourceRomanOut << sr;
                    words << QVariantMap{{QStringLiteral("source"), raw},
                        {QStringLiteral("target"),
                         prefix + joined + suffix},
                        {QStringLiteral("roman"), r},
                        {QStringLiteral("sourceRoman"), sr},
                        {QStringLiteral("known"), true},
                        {QStringLiteral("derived"), false}};
                    sentenceStart = suffix.contains(
                        QRegularExpression(QStringLiteral("[.!?।]")));
                    ++known; ++total; continue;
                }
            }
        }
        // URLs, emails, @mentions and #hashtags are not words
        // to gloss: they pass through untouched and count as
        // known, flagged passthrough in the breakdown.
        {
            static const QRegularExpression passRe(QStringLiteral(
                "^(https?://\\S+|www\\.\\S+|"
                "[\\w.+-]+@[\\w-]+(\\.[\\w-]+)+|"
                "[@#][\\p{L}\\p{N}_]+)$"));
            if (passRe.match(raw).hasMatch()) {
                out << raw;
                romanOut << raw;
                words << QVariantMap{
                    {QStringLiteral("source"), raw},
                    {QStringLiteral("target"), raw},
                    {QStringLiteral("roman"), raw},
                    {QStringLiteral("known"), true},
                    {QStringLiteral("derived"), false},
                    {QStringLiteral("passthrough"), true}};
                ++known; ++total; continue;
            }
        }
        out << QStringLiteral("[?") + raw + QStringLiteral("]");
        unknown << raw;
        // Offer did-you-mean fixes from the dictionary; the word
        // itself stays marked unknown until the user picks one.
        QString core = raw;
        core.remove(lead); core.remove(trail);
        words << QVariantMap{{QStringLiteral("source"), raw},
            {QStringLiteral("target"), QStringLiteral("[?") + raw + QStringLiteral("]")},
            {QStringLiteral("roman"), QString()}, {QStringLiteral("known"), false},
            {QStringLiteral("derived"), false},
            {QStringLiteral("suggestions"), correctionsFor(core, from)}};
        ++total;
    }
    QString result = out.join(QLatin1Char(' '));
    if (to != QStringLiteral("en")) {
        // Devanagari punctuation spacing: no space before the
        // danda or other closing punctuation, one space after a
        // danda that runs into the next word.
        result.replace(QRegularExpression(
                           QStringLiteral("\\s+([।॥,.!?;:])")),
                       QStringLiteral("\\1"));
        result.replace(QRegularExpression(
                           QStringLiteral("([।॥])(\\S)")),
                       QStringLiteral("\\1 \\2"));
    }
    return QVariant(QVariantMap{
        {QStringLiteral("result"), result},
        {QStringLiteral("roman"), romanOut.join(QLatin1Char(' '))},
        {QStringLiteral("sourceRoman"),
         sourceRomanOut.join(QLatin1Char(' '))},
        {QStringLiteral("numberWords"), numberWords},
        {QStringLiteral("known"), known}, {QStringLiteral("total"), total},
        {QStringLiteral("derived"), derived},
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
    QSet<QString> seen; // hello/hi share नमस्ते: offer it once
    // The user's own glossary completes first.
    for (const QVariant& v : m_glossary) {
        const QVariantMap g = v.toMap();
        const QString w = lang == QStringLiteral("hi")
            ? g.value("hi").toString()
            : lang == QStringLiteral("mr")
                ? g.value("mr").toString()
                : g.value("en").toString();
        const QString r = lang == QStringLiteral("mr")
            ? g.value("mrRoman").toString()
            : g.value("roman").toString();
        if (!(w.toLower().startsWith(p)
              || (lang != QStringLiteral("en") && r.startsWith(p)))
            || seen.contains(w.toLower()))
            continue;
        seen.insert(w.toLower());
        out << QVariantMap{{QStringLiteral("word"), w},
            {QStringLiteral("gloss"), lang == QStringLiteral("en")
                 ? g.value("hi").toString()
                 : g.value("en").toString()},
            {QStringLiteral("roman"), lang == QStringLiteral("en")
                 ? g.value("roman").toString() : r},
            {QStringLiteral("custom"), true},
            {QStringLiteral("ipa"), lang == QStringLiteral("en")
                 ? ipaTable().value(w.toLower()) : QString()}};
    }
    for (const Entry& e : entries()) {
        QString w = field(e, lang);
        bool hit = w.toLower().startsWith(p)
            || (lang != QStringLiteral("en") && romanOf(e, lang).startsWith(p));
        if (!hit || seen.contains(w.toLower())) continue;
        seen.insert(w.toLower());
        out << QVariantMap{{QStringLiteral("word"), w},
            {QStringLiteral("gloss"), lang == QStringLiteral("en") ? e.hi : e.en},
            // gloss is Hindi for English input; roman below matches it
            {QStringLiteral("roman"), romanOf(e, lang == QStringLiteral("en")
                                                 ? QStringLiteral("hi") : lang)},
            {QStringLiteral("custom"), false},
            {QStringLiteral("ipa"), lang == QStringLiteral("en")
                 ? ipaTable().value(w.toLower()) : QString()}};
    }
    // No prefix hit at all: offer did-you-mean fixes instead,
    // flagged fuzzy so the UI can label them as corrections.
    if (out.isEmpty() && p.size() >= 4) {
        for (const QVariant& c : correctionsFor(p, lang)) {
            const QVariantMap m = c.toMap();
            out << QVariantMap{
                {QStringLiteral("word"), m.value("word")},
                {QStringLiteral("gloss"), m.value("gloss")},
                {QStringLiteral("roman"), m.value("roman")},
                {QStringLiteral("custom"), false},
                {QStringLiteral("fuzzy"), true},
                {QStringLiteral("ipa"), lang == QStringLiteral("en")
                     ? ipaTable().value(
                           m.value("word").toString().toLower())
                     : QString()}};
        }
        return QVariant(out);
    }
    // Shortest completion first ("go" -> go, good, goodbye...),
    // dictionary order breaks ties.
    std::stable_sort(out.begin(), out.end(),
                     [](const QVariant& a, const QVariant& b) {
                         const bool ca = a.toMap().value("custom").toBool();
                         const bool cb = b.toMap().value("custom").toBool();
                         if (ca != cb) return ca;
                         return a.toMap().value("word").toString().size()
                             < b.toMap().value("word").toString().size();
                     });
    while (out.size() > 8) out.removeLast();
    return QVariant(out);
}
QVariant TranslateBackend::corrections(const QString& word,
                                       const QString& lang) const {
    QString core = word.trimmed();
    core.remove(QRegularExpression(QStringLiteral("^[\"'(]+")));
    core.remove(QRegularExpression(QStringLiteral("[.,!?;:\"']+$")));
    return QVariant(correctionsFor(core, lang));
}
QVariant TranslateBackend::searchDictionary(const QString& query) const {
    const QString q = query.trimmed().toLower();
    QVariantList out;
    if (q.isEmpty()) return QVariant(out);
    struct Hit { int rank, len, order; QVariantMap row; };
    QVector<Hit> hits;
    // Bundled entries plus the user's glossary (flagged custom,
    // ranked ahead of bundled hits at the same rank).
    QVector<Entry> list = entries();
    const int bundled = int(list.size());
    for (const QVariant& v : m_glossary) {
        const QVariantMap g = v.toMap();
        list << Entry{g.value("en").toString(),
                      g.value("hi").toString(),
                      g.value("roman").toString(),
                      g.value("mr").toString(),
                      g.value("mrRoman").toString()};
    }
    for (int i = 0; i < list.size(); ++i) {
        const Entry& e = list[i];
        // Field order is the matched-field tie-break: a query that
        // hits English and a romanisation equally reports English.
        const QVector<QPair<QString, QString>> fields = {
            {QStringLiteral("en"), e.en}, {QStringLiteral("hi"), e.hi},
            {QStringLiteral("mr"), e.mr}, {QStringLiteral("roman"), e.roman},
            {QStringLiteral("mrRoman"), e.mrRoman}};
        int bestRank = 4;
        QString matched;
        for (const auto& [name, value] : fields) {
            const QString v = value.toLower();
            QString flat = v;
            flat.remove(QLatin1Char(' '));
            QString qFlat = q;
            qFlat.remove(QLatin1Char(' '));
            int rank = 4;
            if (v == q) rank = 0;
            else if (flat == qFlat) rank = 1; // "thankyou"
            else if (v.startsWith(q)) rank = 1;
            else if (v.contains(QLatin1Char(' ') + q)) rank = 2;
            else if (v.contains(q)) rank = 3;
            if (rank < bestRank) { bestRank = rank; matched = name; }
            if (bestRank == 0) break;
        }
        if (bestRank > 3) continue;
        const bool custom = i >= bundled;
        hits << Hit{bestRank, int(e.en.size()),
            custom ? i - bundled - 100000 : i,
            QVariantMap{{QStringLiteral("en"), e.en},
                {QStringLiteral("hi"), e.hi}, {QStringLiteral("mr"), e.mr},
                {QStringLiteral("roman"), e.roman},
                {QStringLiteral("mrRoman"), e.mrRoman},
                {QStringLiteral("matched"), matched},
                {QStringLiteral("custom"), custom},
                {QStringLiteral("ipa"),
                 ipaTable().value(e.en.toLower())},
                {QStringLiteral("alternatives"),
                 alternativesFor(e.en, QStringLiteral("en"))},
                {QStringLiteral("example"), exampleFor(e.en)}}};
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
        if (a.rank != b.rank) return a.rank < b.rank;
        if (a.len != b.len) return a.len < b.len;
        return a.order < b.order;
    });
    for (const Hit& h : hits) {
        out << h.row;
        if (out.size() >= 24) break;
    }
    return QVariant(out);
}
QVariant TranslateBackend::phrasebookCategories() const {
    auto cat = [](const QString& name, const QStringList& phrases) {
        return QVariantMap{{QStringLiteral("category"), name},
                           {QStringLiteral("phrases"), phrases}};
    };
    return QVariant(QVariantList{
        cat(QStringLiteral("Everyday"),
            {QStringLiteral("Hello"), QStringLiteral("Thank you"),
             QStringLiteral("Please"), QStringLiteral("Good morning"),
             QStringLiteral("Good night"), QStringLiteral("How are you"),
             QStringLiteral("I am fine"), QStringLiteral("See you later"),
             QStringLiteral("Congratulations"),
             QStringLiteral("Happy birthday")}),
        cat(QStringLiteral("Travel"),
            {QStringLiteral("Where is"), QStringLiteral("How much"),
             QStringLiteral("How far"), QStringLiteral("Go straight"),
             QStringLiteral("Turn left"), QStringLiteral("Turn right"),
             QStringLiteral("Where is the bathroom"),
             QStringLiteral("I am lost"), QStringLiteral("Airport"),
             QStringLiteral("Station"), QStringLiteral("Ticket"),
             QStringLiteral("Hotel")}),
        cat(QStringLiteral("Emergency"),
            {QStringLiteral("Help me"), QStringLiteral("I need help"),
             QStringLiteral("Call the police"),
             QStringLiteral("I do not understand"),
             QStringLiteral("Speak slowly"), QStringLiteral("Hospital"),
             QStringLiteral("Doctor"), QStringLiteral("Medicine"),
             QStringLiteral("Pharmacy"), QStringLiteral("Ambulance")}),
        cat(QStringLiteral("Food"),
            {QStringLiteral("Water"), QStringLiteral("Tea"),
             QStringLiteral("Coffee"), QStringLiteral("Breakfast"),
             QStringLiteral("Lunch"), QStringLiteral("Dinner"),
             QStringLiteral("I am hungry"),
             QStringLiteral("I am thirsty"),
             QStringLiteral("How much does it cost")}),
        cat(QStringLiteral("Time"),
            {QStringLiteral("Today"), QStringLiteral("Tomorrow"),
             QStringLiteral("Yesterday"), QStringLiteral("Next week"),
             QStringLiteral("Last week"),
             QStringLiteral("What time is it"),
             QStringLiteral("Morning"), QStringLiteral("Evening")}),
        cat(QStringLiteral("School"),
            {QStringLiteral("Exam"), QStringLiteral("Homework"),
             QStringLiteral("Library"), QStringLiteral("Notebook"),
             QStringLiteral("Teacher"), QStringLiteral("Student"),
             QStringLiteral("Lesson"),
             QStringLiteral("I am a student")}),
        cat(QStringLiteral("Health"),
            {QStringLiteral("Fever"),
             QStringLiteral("I have a fever"),
             QStringLiteral("I need a doctor"),
             QStringLiteral("Hospital"), QStringLiteral("Medicine"),
             QStringLiteral("Take this medicine"),
             QStringLiteral("Rest"),
             QStringLiteral("Are you okay")}),
        cat(QStringLiteral("Shopping"),
            {QStringLiteral("Market"), QStringLiteral("Shop"),
             QStringLiteral("Price"),
             QStringLiteral("How much does it cost"),
             QStringLiteral("Bill please"),
             QStringLiteral("Cheap"), QStringLiteral("Expensive"),
             QStringLiteral("Money")}),
        cat(QStringLiteral("Home"),
            {QStringLiteral("I am at home"),
             QStringLiteral("Open the window"),
             QStringLiteral("Close the window"),
             QStringLiteral("Turn on the light"),
             QStringLiteral("Turn off the light"),
             QStringLiteral("Where is the key"),
             QStringLiteral("Kitchen"),
             QStringLiteral("Bedroom")}),
        cat(QStringLiteral("Work"),
            {QStringLiteral("Good work"),
             QStringLiteral("Well done"),
             QStringLiteral("I am busy"),
             QStringLiteral("Please wait"),
             QStringLiteral("One minute please"),
             QStringLiteral("I agree"),
             QStringLiteral("Be careful"),
             QStringLiteral("Hurry up")}),
        cat(QStringLiteral("Questions"),
            {QStringLiteral("What is this"),
             QStringLiteral("Who is that"),
             QStringLiteral("When will you come"),
             QStringLiteral("Why not"),
             QStringLiteral("How do you say"),
             QStringLiteral("Which one"),
             QStringLiteral("Whose is this"),
             QStringLiteral("How old are you")}),
        cat(QStringLiteral("Weather"),
            {QStringLiteral("It is raining"),
             QStringLiteral("It is hot"),
             QStringLiteral("It is cold"),
             QStringLiteral("Cloudy"), QStringLiteral("Sunny"),
             QStringLiteral("Windy"), QStringLiteral("Foggy"),
             QStringLiteral("Umbrella"),
             QStringLiteral("Temperature")}),
        cat(QStringLiteral("Body"),
            {QStringLiteral("Eye"), QStringLiteral("Hand"),
             QStringLiteral("Head"), QStringLiteral("Heart"),
             QStringLiteral("Nose"), QStringLiteral("Ear"),
             QStringLiteral("Mouth"), QStringLiteral("Hair"),
             QStringLiteral("Foot"), QStringLiteral("Tooth")}),
        cat(QStringLiteral("Transport"),
            {QStringLiteral("Where are you going"),
             QStringLiteral("I want to go"),
             QStringLiteral("How much is the fare"),
             QStringLiteral("Stop the bus"),
             QStringLiteral("Is this seat free"),
             QStringLiteral("Auto rickshaw"),
             QStringLiteral("Metro"), QStringLiteral("Flight"),
             QStringLiteral("Petrol"),
             QStringLiteral("Helmet")}),
        cat(QStringLiteral("Bargaining"),
            {QStringLiteral("Too expensive"),
             QStringLiteral("Please reduce the price"),
             QStringLiteral("Show me another"),
             QStringLiteral("I want to buy"),
             QStringLiteral("Do you have change"),
             QStringLiteral("Receipt"),
             QStringLiteral("Customer"),
             QStringLiteral("Size"),
             QStringLiteral("Colour")}),
        cat(QStringLiteral("Family"),
            {QStringLiteral("Mother"), QStringLiteral("Father"),
             QStringLiteral("Elder brother"),
             QStringLiteral("Elder sister"),
             QStringLiteral("Younger brother"),
             QStringLiteral("Younger sister"),
             QStringLiteral("Parents"),
             QStringLiteral("Grandparents"),
             QStringLiteral("Nephew"), QStringLiteral("Niece"),
             QStringLiteral("Relatives")}),
        cat(QStringLiteral("Places"),
            {QStringLiteral("Temple"), QStringLiteral("Mosque"),
             QStringLiteral("Church"),
             QStringLiteral("Post office"),
             QStringLiteral("Police station"),
             QStringLiteral("Park"), QStringLiteral("Field"),
             QStringLiteral("Desert"), QStringLiteral("Valley"),
             QStringLiteral("Bridge")}),
        cat(QStringLiteral("Digital"),
            {QStringLiteral("Phone"), QStringLiteral("Computer"),
             QStringLiteral("Internet"),
             QStringLiteral("Password"),
             QStringLiteral("Website"),
             QStringLiteral("Download"),
             QStringLiteral("Search"), QStringLiteral("Message"),
             QStringLiteral("Send a message")}),
    });
}
QStringList TranslateBackend::phrasebook() const {
    QStringList out;
    for (const QVariant& c : phrasebookCategories().toList())
        out += c.toMap().value("phrases").toStringList();
    return out;
}
bool TranslateBackend::setLanguagePair(const QString& from,
                                       const QString& to) {
    if (!GlassLanguages::validPair(from, to)) return false;
    m_savedFrom = from;
    m_savedTo = to;
    QVariantList recent;
    recent << QVariantMap{{QStringLiteral("from"), from},
                          {QStringLiteral("to"), to}};
    for (const QVariant& v : m_recentPairs) {
        QVariantMap m = v.toMap();
        if (m.value("from").toString() == from
            && m.value("to").toString() == to) continue;
        recent << v;
        if (recent.size() >= 5) break;
    }
    m_recentPairs = recent;
    save(); emit changed();
    return true;
}
QVariant TranslateBackend::numberWord(qint64 value,
                                      const QString& lang) const {
    const QPair<QString, QString> form =
        validLang(lang) ? numberForm(value, lang)
                        : QPair<QString, QString>();
    return QVariant(QVariantMap{
        {QStringLiteral("value"), value},
        {QStringLiteral("word"), form.first},
        {QStringLiteral("roman"), form.second},
        {QStringLiteral("known"), !form.first.isEmpty()}});
}
QString TranslateBackend::shareText(const QString& source,
                                    const QString& target,
                                    const QString& from,
                                    const QString& to,
                                    const QString& roman) const {
    if (source.trimmed().isEmpty() || target.trimmed().isEmpty())
        return QString();
    auto name = [](const QString& lang) {
        return GlassLanguages::nameFor(lang);
    };
    QString out = name(from) + QStringLiteral(": ") + source.trimmed()
        + QLatin1Char('\n') + name(to) + QStringLiteral(": ")
        + target.trimmed();
    if (!roman.trimmed().isEmpty() && to != QStringLiteral("en"))
        out += QLatin1Char('\n') + QStringLiteral("Roman: ")
            + roman.trimmed();
    return out;
}
void TranslateBackend::clearError() {
    if (m_error.isEmpty()) return;
    m_error.clear(); emit changed();
}
void TranslateBackend::clearFavourites() {
    if (m_favourites.isEmpty()) return;
    m_undoKind = QStringLiteral("favourites");
    m_undoSnapshot = m_favourites;
    m_favourites.clear(); save(); emit changed();
}
QVariant TranslateBackend::detectLanguage(const QString& text) const {
    // Characteristic function words separate Hindi from Marathi
    // where the shared vocabulary cannot (है/नहीं/मुझे vs
    // आहे/नाही/मला; hai/nahin vs aahe/naahi). Plain dictionary
    // hits count once, characteristic words three times.
    static const QHash<QString, QSet<QString>> characteristic = {
        {QStringLiteral("en"),
         {QStringLiteral("the"), QStringLiteral("is"),
          QStringLiteral("are"), QStringLiteral("and"),
          QStringLiteral("of"), QStringLiteral("to"),
          QStringLiteral("in"), QStringLiteral("my"),
          QStringLiteral("your"), QStringLiteral("please"),
          QStringLiteral("thank"), QStringLiteral("you"),
          QStringLiteral("what"), QStringLiteral("where"),
          QStringLiteral("how"), QStringLiteral("i")}},
        {QStringLiteral("hi"),
         {QStringLiteral("है"), QStringLiteral("हैं"),
          QStringLiteral("नहीं"), QStringLiteral("मुझे"),
          QStringLiteral("आप"), QStringLiteral("कैसे"),
          QStringLiteral("क्या"), QStringLiteral("मेरा"),
          QStringLiteral("चाहिए"), QStringLiteral("hai"),
          QStringLiteral("hain"), QStringLiteral("nahin"),
          QStringLiteral("mujhe"), QStringLiteral("aap"),
          QStringLiteral("kaise"), QStringLiteral("kya"),
          QStringLiteral("mera"), QStringLiteral("chaahiye"),
          QStringLiteral("में"), QStringLiteral("का"),
          QStringLiteral("की"), QStringLiteral("को"),
          QStringLiteral("से"), QStringLiteral("और"),
          QStringLiteral("mein"), QStringLiteral("ka"),
          QStringLiteral("ki"), QStringLiteral("ko"),
          QStringLiteral("se"), QStringLiteral("aur"),
          QStringLiteral("भी"), QStringLiteral("यह"),
          QStringLiteral("वह"), QStringLiteral("bhi"),
          QStringLiteral("yah"), QStringLiteral("vah"),
          QStringLiteral("होगा"), QStringLiteral("करना"),
          QStringLiteral("रहा"), QStringLiteral("रही"),
          QStringLiteral("गया"), QStringLiteral("गई"),
          QStringLiteral("hoga"), QStringLiteral("karna"),
          QStringLiteral("raha"), QStringLiteral("gaya")}},
        {QStringLiteral("mr"),
         {QStringLiteral("आहे"), QStringLiteral("आहेत"),
          QStringLiteral("नाही"), QStringLiteral("मला"),
          QStringLiteral("तुम्ही"), QStringLiteral("कसे"),
          QStringLiteral("काय"), QStringLiteral("माझा"),
          QStringLiteral("हवी"), QStringLiteral("हवं"),
          QStringLiteral("aahe"), QStringLiteral("aahet"),
          QStringLiteral("naahi"), QStringLiteral("malaa"),
          QStringLiteral("tumhi"), QStringLiteral("kase"),
          QStringLiteral("kaay"), QStringLiteral("maaza"),
          QStringLiteral("havi"), QStringLiteral("आणि"),
          QStringLiteral("मध्ये"), QStringLiteral("हे"),
          QStringLiteral("ते"), QStringLiteral("aani"),
          QStringLiteral("madhye"), QStringLiteral("he"),
          QStringLiteral("होता"), QStringLiteral("होती"),
          QStringLiteral("केले"), QStringLiteral("गेला"),
          QStringLiteral("गेली"), QStringLiteral("पाहिजे"),
          QStringLiteral("paahije")}},
    };
    int devanagari = 0, latin = 0;
    for (QChar c : text) {
        if (c.unicode() >= 0x0900 && c.unicode() <= 0x097F) ++devanagari;
        else if (c.isLetter()) ++latin;
    }
    const QString script = devanagari == 0 && latin == 0
        ? QStringLiteral("none")
        : devanagari >= latin ? QStringLiteral("devanagari")
                              : QStringLiteral("latin");
    QStringList tokens = text.toLower().split(
        QRegularExpression(QStringLiteral("[^\\p{L}\\p{M}\\p{N}]+")),
        Qt::SkipEmptyParts);
    QHash<QString, int> score;
    for (const QString& lang : {QStringLiteral("en"),
                                QStringLiteral("hi"),
                                QStringLiteral("mr")}) {
        // Devanagari text cannot be English; Latin text is
        // scored for all three (romanised Hindi/Marathi).
        if (script == QStringLiteral("devanagari")
            && lang == QStringLiteral("en")) continue;
        const QHash<QString, int>& idx = indexFor(lang);
        int n = 0;
        for (const QString& token : tokens) {
            if (idx.contains(token)) ++n;
            if (characteristic.value(lang).contains(token)) n += 3;
        }
        score.insert(lang, n);
    }
    QString best;
    int bestScore = 0, runnerUp = 0;
    for (auto it = score.constBegin(); it != score.constEnd(); ++it) {
        if (it.value() > bestScore) {
            runnerUp = bestScore;
            bestScore = it.value();
            best = it.key();
        } else if (it.value() > runnerUp) {
            runnerUp = it.value();
        }
    }
    const bool confident = bestScore > 0 && bestScore > runnerUp;
    // Confidence is the winner's share of the scored evidence,
    // damped so one shared word never reads as certainty; a tie
    // stays unconfident with lang "" whatever the percentage.
    const int confidence = bestScore == 0 ? 0
        : int(qRound(100.0 * bestScore
                     / (bestScore + runnerUp + 2)));
    QVariantList candidates;
    for (const QString& lang : {QStringLiteral("en"),
                                QStringLiteral("hi"),
                                QStringLiteral("mr")})
        candidates << QVariantMap{{QStringLiteral("lang"), lang},
            {QStringLiteral("score"), score.value(lang)}};
    std::sort(candidates.begin(), candidates.end(),
              [](const QVariant& a, const QVariant& b) {
                  return a.toMap().value("score").toInt()
                      > b.toMap().value("score").toInt();
              });
    return QVariant(QVariantMap{
        {QStringLiteral("lang"), confident ? best : QString()},
        {QStringLiteral("script"), script},
        {QStringLiteral("score"), bestScore},
        {QStringLiteral("runnerUp"), runnerUp},
        {QStringLiteral("margin"), bestScore - runnerUp},
        {QStringLiteral("confidence"), confidence},
        {QStringLiteral("candidates"), candidates},
        {QStringLiteral("confident"), confident}});
}
void TranslateBackend::recordHistory(const QString& source, const QString& target,
                                     const QString& from, const QString& to) {
    if (source.trimmed().isEmpty() || target.trimmed().isEmpty()) return;
    // Re-translating something already in history moves it to
    // the top with the fresh target/time instead of duplicating.
    for (int i = 0; i < m_history.size(); ++i) {
        QVariantMap m = m_history[i].toMap();
        if (m.value("source").toString() == source
            && m.value("from").toString() == from
            && m.value("to").toString() == to) {
            m_history.removeAt(i);
            break;
        }
    }
    m_history.prepend(QVariantMap{{QStringLiteral("source"), source},
        {QStringLiteral("target"), target}, {QStringLiteral("from"), from},
        {QStringLiteral("to"), to},
        {QStringLiteral("at"), QDateTime::currentMSecsSinceEpoch()}});
    while (m_history.size() > 50) m_history.removeLast();
    save(); emit changed();
}
void TranslateBackend::clearHistory() {
    if (m_history.isEmpty()) return;
    m_undoKind = QStringLiteral("history");
    m_undoSnapshot = m_history;
    m_history.clear(); save(); emit changed();
}
bool TranslateBackend::undoClear() {
    if (m_undoKind.isEmpty()) return false;
    if (m_undoKind == QStringLiteral("history"))
        m_history = m_undoSnapshot;
    else
        m_favourites = m_undoSnapshot;
    m_undoKind.clear();
    m_undoSnapshot.clear();
    save(); emit changed();
    return true;
}
void TranslateBackend::setPaneFontSize(int size) {
    const int clamped = qBound(14, size, 28);
    if (clamped == m_paneFontSize) return;
    m_paneFontSize = clamped;
    save(); emit changed();
}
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
        {QStringLiteral("to"), to},
        {QStringLiteral("at"), QDateTime::currentMSecsSinceEpoch()}});
    while (m_favourites.size() > 100) m_favourites.removeLast();
    save(); emit changed(); return true;
}
void TranslateBackend::removeFavourite(int index) {
    if (index >= 0 && index < m_favourites.size()) {
        m_favourites.removeAt(index); save(); emit changed(); } }
bool TranslateBackend::copyText(const QString& text) {
    QClipboard* clip = QGuiApplication::clipboard();
    if (!clip) return false;
    m_lastCopied = text; // clipboard watch must not echo our copy
    clip->setText(text);
    return true;
}
QString TranslateBackend::clipboardText() const {
    QClipboard* clip = QGuiApplication::clipboard();
    return clip ? clip->text() : QString();
}
void TranslateBackend::setClipboardWatch(bool on) {
    if (m_clipboardWatch == on) return;
    m_clipboardWatch = on;
    if (on) m_lastClipboard = clipboardWatchSeed();
    save(); emit changed();
}
bool TranslateBackend::addGlossaryEntry(const QString& en,
                                        const QString& hi,
                                        const QString& roman,
                                        const QString& mr,
                                        const QString& mrRoman) {
    const QString e = en.trimmed().toLower();
    QString h = hi.trimmed(), m = mr.trimmed();
    if (e.isEmpty() || (h.isEmpty() && m.isEmpty())) return false;
    if (h.isEmpty()) h = m;
    if (m.isEmpty()) m = h;
    const QVariantMap entry{
        {QStringLiteral("en"), e}, {QStringLiteral("hi"), h},
        {QStringLiteral("roman"), roman.trimmed()},
        {QStringLiteral("mr"), m},
        {QStringLiteral("mrRoman"), mrRoman.trimmed().isEmpty()
             ? roman.trimmed() : mrRoman.trimmed()},
        {QStringLiteral("at"), QDateTime::currentMSecsSinceEpoch()}};
    for (int i = 0; i < m_glossary.size(); ++i) {
        if (m_glossary[i].toMap().value("en").toString() == e) {
            m_glossary[i] = entry;
            save(); emit changed();
            return true;
        }
    }
    m_glossary.prepend(entry);
    while (m_glossary.size() > 500) m_glossary.removeLast();
    save(); emit changed();
    return true;
}
void TranslateBackend::removeGlossaryEntry(int index) {
    if (index >= 0 && index < m_glossary.size()) {
        m_glossary.removeAt(index); save(); emit changed(); } }
void TranslateBackend::clearGlossary() {
    if (m_glossary.isEmpty()) return;
    m_glossary.clear(); save(); emit changed();
}
namespace {
// Security batch421: one TSV cell from stored text. Stored
// source/target/glossary text is untrusted (pasted, imported,
// OCR/clipboard, online results), so tab/CR/LF/control chars
// fold to spaces -- they must not forge extra cells or rows --
// and a cell whose first non-space character would start a
// spreadsheet formula/DDE payload (= + - @ | %) is quoted with
// a leading apostrophe, the standard text-marker. Normal words
// pass through unchanged.
QString tsvCell(QString text) {
    for (QChar& c : text)
        if (c.unicode() < 0x20 || c.unicode() == 0x7f)
            c = QLatin1Char(' ');
    const QString trimmed = text.trimmed();
    if (!trimmed.isEmpty()
        && QStringLiteral("=+-@|%").contains(trimmed.at(0)))
        text.prepend(QLatin1Char('\''));
    return text;
}
} // namespace
QString TranslateBackend::exportGlossary() const {
    QStringList lines;
    lines << QStringLiteral("# Vision Translate glossary: "
                            "english\\thindi\\troman\\tmarathi\\t"
                            "marathi-roman");
    for (const QVariant& v : m_glossary) {
        const QVariantMap g = v.toMap();
        lines << QStringList{tsvCell(g.value("en").toString()),
                             tsvCell(g.value("hi").toString()),
                             tsvCell(g.value("roman").toString()),
                             tsvCell(g.value("mr").toString()),
                             tsvCell(g.value("mrRoman").toString())}
                     .join(QLatin1Char('\t'));
    }
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}
QVariant TranslateBackend::importGlossary(const QString& text) {
    int added = 0, updated = 0, skipped = 0, duplicates = 0;
    QVariantList problems;
    QSet<QString> seenInFile;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (int li = 0; li < lines.size(); ++li) {
        const QString line = lines[li].trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        QStringList parts;
        if (line.contains(QLatin1Char('\t')))
            parts = line.split(QLatin1Char('\t'));
        else if (line.contains(QLatin1Char('='))) {
            const qsizetype at = line.indexOf(QLatin1Char('='));
            parts = {line.left(at), line.mid(at + 1)};
        } else if (line.contains(QLatin1Char(',')))
            parts = line.split(QLatin1Char(','));
        auto problem = [&](const QString& reason) {
            if (problems.size() < 20)
                problems << QVariantMap{
                    {QStringLiteral("line"), li + 1},
                    {QStringLiteral("reason"), reason}};
        };
        if (parts.isEmpty()) {
            ++skipped;
            problem(QStringLiteral("no-separator"));
            continue;
        }
        while (parts.size() < 5) parts << QString();
        const QString head = parts[0].trimmed().toLower();
        if (head.isEmpty()) {
            ++skipped;
            problem(QStringLiteral("missing-english"));
            continue;
        }
        if (parts[1].trimmed().isEmpty()
            && parts[3].trimmed().isEmpty()) {
            ++skipped;
            problem(QStringLiteral("missing-meaning"));
            continue;
        }
        // The same headword twice in one file: the later row
        // wins (as an update), but it is reported so a merged
        // file with conflicting rows is not silent.
        if (seenInFile.contains(head)) {
            ++duplicates;
            problem(QStringLiteral("duplicate-in-file"));
        }
        seenInFile.insert(head);
        bool existed = false;
        for (const QVariant& v : m_glossary)
            if (v.toMap().value("en").toString() == head)
                existed = true;
        if (addGlossaryEntry(parts[0], parts[1], parts[2],
                             parts[3], parts[4]))
            existed ? ++updated : ++added;
        else {
            ++skipped;
            problem(QStringLiteral("invalid"));
        }
    }
    return QVariant(QVariantMap{{QStringLiteral("added"), added},
                                {QStringLiteral("updated"), updated},
                                {QStringLiteral("skipped"), skipped},
                                {QStringLiteral("duplicates"),
                                 duplicates},
                                {QStringLiteral("problems"),
                                 problems}});
}
// Glossary health notes: entries that override a bundled
// dictionary headword (allowed, but worth knowing), and two
// headwords sharing one Hindi or Marathi gloss (often a
// copy-paste slip). Notes only — nothing is changed.
QVariant TranslateBackend::glossaryIssues() const {
    QVariantList out;
    static const QString enLang = QStringLiteral("en");
    const QHash<QString, int>& enIdx = indexFor(enLang);
    QHash<QString, QString> byHi, byMr;
    for (const QVariant& v : m_glossary) {
        const QVariantMap g = v.toMap();
        const QString en = g.value("en").toString();
        if (enIdx.contains(en))
            out << QVariantMap{
                {QStringLiteral("en"), en},
                {QStringLiteral("kind"),
                 QStringLiteral("overrides-dictionary")},
                {QStringLiteral("detail"),
                 entries()[enIdx.value(en)].hi}};
        const QString hi = g.value("hi").toString();
        const QString mr = g.value("mr").toString();
        if (!hi.isEmpty() && byHi.contains(hi)
            && byHi.value(hi) != en)
            out << QVariantMap{
                {QStringLiteral("en"), en},
                {QStringLiteral("kind"),
                 QStringLiteral("same-hindi")},
                {QStringLiteral("detail"), byHi.value(hi)}};
        if (!mr.isEmpty() && mr != hi && byMr.contains(mr)
            && byMr.value(mr) != en)
            out << QVariantMap{
                {QStringLiteral("en"), en},
                {QStringLiteral("kind"),
                 QStringLiteral("same-marathi")},
                {QStringLiteral("detail"), byMr.value(mr)}};
        if (!hi.isEmpty() && !byHi.contains(hi)) byHi.insert(hi, en);
        if (!mr.isEmpty() && !byMr.contains(mr)) byMr.insert(mr, en);
    }
    return QVariant(out);
}
QString TranslateBackend::exportList(const QString& kind,
                                     const QString& format) const {
    const QVariantList& list = kind == QStringLiteral("favourites")
        ? m_favourites : m_history;
    if (list.isEmpty()) return QString();
    if (format == QStringLiteral("tsv")) {
        QStringList lines{QStringLiteral(
            "# Vision Translate list: from\tto\tsource\ttarget")};
        for (const QVariant& v : list) {
            const QVariantMap m = v.toMap();
            lines << QStringList{tsvCell(m.value("from").toString()),
                                 tsvCell(m.value("to").toString()),
                                 tsvCell(m.value("source").toString()),
                                 tsvCell(m.value("target").toString())}
                         .join(QLatin1Char('\t'));
        }
        return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
    }
    auto name = [](const QString& lang) {
        return GlassLanguages::nameFor(lang);
    };
    QStringList blocks;
    blocks << (kind == QStringLiteral("favourites")
                   ? QStringLiteral("Vision Translate favourites")
                   : QStringLiteral("Vision Translate history"));
    for (const QVariant& v : list) {
        const QVariantMap m = v.toMap();
        blocks << QString()
            + name(m.value("from").toString())
            + QStringLiteral(": ") + m.value("source").toString()
            + QLatin1Char('\n')
            + name(m.value("to").toString())
            + QStringLiteral(": ") + m.value("target").toString();
    }
    return blocks.join(QStringLiteral("\n\n")) + QLatin1Char('\n');
}
namespace {
QString localPathOf(const QString& pathOrUrl) {
    if (pathOrUrl.startsWith(QStringLiteral("file:")))
        return QUrl(pathOrUrl).toLocalFile();
    return pathOrUrl;
}
} // namespace
QVariant TranslateBackend::readTextFile(const QString& pathOrUrl) {
    const QString path = localPathOf(pathOrUrl);
    QFile f(path);
    auto fail = [this](const QString& why) {
        m_error = why; emit changed();
        return QVariant(QVariantMap{{QStringLiteral("ok"), false},
                                    {QStringLiteral("text"), QString()}});
    };
    if (path.isEmpty() || !f.exists())
        return fail(tr("That file could not be found, so nothing "
                       "was imported."));
    if (f.size() > 262144)
        return fail(tr("That file is larger than 256 KiB, so it "
                       "was not imported."));
    if (!f.open(QIODevice::ReadOnly))
        return fail(tr("That file could not be opened, so nothing "
                       "was imported."));
    const QByteArray bytes = f.readAll();
    if (bytes.contains('\0'))
        return fail(tr("That file looks binary, not plain text, "
                       "so nothing was imported."));
    return QVariant(QVariantMap{
        {QStringLiteral("ok"), true},
        {QStringLiteral("text"), QString::fromUtf8(bytes)}});
}
bool TranslateBackend::writeTextFile(const QString& pathOrUrl,
                                     const QString& content) {
    const QString path = localPathOf(pathOrUrl);
    QFile f(path);
    if (path.isEmpty() || !f.open(QIODevice::WriteOnly
                                   | QIODevice::Truncate)) {
        m_error = tr("That file could not be written, so nothing "
                     "was exported.");
        emit changed();
        return false;
    }
    const QByteArray bytes = content.toUtf8();
    if (f.write(bytes) != bytes.size()) {
        m_error = tr("Writing that file failed partway, so the "
                     "export may be incomplete.");
        emit changed();
        return false;
    }
    return true;
}
namespace {
QString flashKey(const QString& source, const QString& from,
                 const QString& to) {
    return source + QLatin1Char('|') + from + QLatin1Char('|') + to;
}
} // namespace
QVariant TranslateBackend::flashcardQueue() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QVariantList out;
    QSet<QString> live;
    for (const QVariant& v : m_favourites) {
        const QVariantMap m = v.toMap();
        const QString key = flashKey(m.value("source").toString(),
                                     m.value("from").toString(),
                                     m.value("to").toString());
        live.insert(key);
        const QVariantMap st = m_flashcards.value(key).toMap();
        const qint64 due = qint64(st.value("due").toDouble());
        out << QVariantMap{
            {QStringLiteral("source"), m.value("source")},
            {QStringLiteral("target"), m.value("target")},
            {QStringLiteral("from"), m.value("from")},
            {QStringLiteral("to"), m.value("to")},
            {QStringLiteral("box"), st.value("box").toInt()},
            {QStringLiteral("due"), due},
            {QStringLiteral("seen"), st.value("seen").toInt()},
            {QStringLiteral("knownCount"), st.value("known").toInt()},
            {QStringLiteral("isDue"), due <= now}};
    }
    // Drop progress for favourites that no longer exist.
    bool pruned = false;
    for (const QString& key : m_flashcards.keys())
        if (!live.contains(key)) {
            m_flashcards.remove(key); pruned = true;
        }
    if (pruned) save();
    std::sort(out.begin(), out.end(),
              [](const QVariant& a, const QVariant& b) {
                  const QVariantMap ma = a.toMap(), mb = b.toMap();
                  if (ma.value("due").toLongLong()
                      != mb.value("due").toLongLong())
                      return ma.value("due").toLongLong()
                          < mb.value("due").toLongLong();
                  return ma.value("box").toInt()
                      < mb.value("box").toInt();
              });
    return QVariant(out);
}
void TranslateBackend::noteFlashGrade() {
    const QDate today = QDate::currentDate();
    const QString day = today.toString(Qt::ISODate);
    if (m_flashLastDay == day) return; // already counted today
    const QDate last = QDate::fromString(m_flashLastDay,
                                         Qt::ISODate);
    m_flashStreak = last.isValid() && last.daysTo(today) == 1
        ? m_flashStreak + 1 : 1;
    m_flashBestStreak = qMax(m_flashBestStreak, m_flashStreak);
    m_flashLastDay = day;
}
QVariant TranslateBackend::gradeFlashcard(const QString& source,
                                          const QString& from,
                                          const QString& to,
                                          bool known) {
    const QString key = flashKey(source, from, to);
    QVariantMap st = m_flashcards.value(key).toMap();
    int box = st.value("box").toInt();
    static const qint64 kDay = 24LL * 60 * 60 * 1000;
    static const qint64 intervals[] = {10LL * 60 * 1000, kDay,
                                       3 * kDay, 7 * kDay,
                                       14 * kDay, 30 * kDay};
    box = known ? qMin(box + 1, 5) : 0;
    const qint64 due = QDateTime::currentMSecsSinceEpoch()
        + intervals[box];
    st[QStringLiteral("box")] = box;
    st[QStringLiteral("due")] = double(due);
    st[QStringLiteral("seen")] = st.value("seen").toInt() + 1;
    st[QStringLiteral("known")] =
        st.value("known").toInt() + (known ? 1 : 0);
    m_flashcards[key] = st;
    noteFlashGrade();
    save(); emit changed();
    return QVariant(QVariantMap{{QStringLiteral("box"), box},
                                {QStringLiteral("due"), due}});
}
QVariant TranslateBackend::flashcardStats() const {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    int due = 0, learned = 0, reviews = 0, knownReviews = 0;
    QVariantList boxes = {0, 0, 0, 0, 0, 0};
    for (const QVariant& v : m_favourites) {
        const QVariantMap m = v.toMap();
        const QVariantMap st = m_flashcards
            .value(flashKey(m.value("source").toString(),
                            m.value("from").toString(),
                            m.value("to").toString()))
            .toMap();
        if (qint64(st.value("due").toDouble()) <= now) ++due;
        if (st.value("box").toInt() >= 3) ++learned;
        reviews += st.value("seen").toInt();
        knownReviews += st.value("known").toInt();
        const int box = qBound(0, st.value("box").toInt(), 5);
        boxes[box] = boxes[box].toInt() + 1;
    }
    // A streak only counts while it is alive: graded today or
    // yesterday. An older last day reports 0, not a stale number.
    const QDate last = QDate::fromString(m_flashLastDay,
                                         Qt::ISODate);
    const bool alive = last.isValid()
        && last.daysTo(QDate::currentDate()) <= 1;
    // Earliest future review, so "nothing due" can say when
    // the next card comes back instead of just zero.
    qint64 nextDue = 0;
    for (const QVariant& v : m_favourites) {
        const QVariantMap m = v.toMap();
        const qint64 d = qint64(m_flashcards
            .value(flashKey(m.value("source").toString(),
                            m.value("from").toString(),
                            m.value("to").toString()))
            .toMap().value("due").toDouble());
        if (d > now && (nextDue == 0 || d < nextDue)) nextDue = d;
    }
    return QVariant(QVariantMap{
        {QStringLiteral("total"), int(m_favourites.size())},
        {QStringLiteral("due"), due},
        {QStringLiteral("learned"), learned},
        {QStringLiteral("reviews"), reviews},
        {QStringLiteral("knownReviews"), knownReviews},
        {QStringLiteral("accuracy"),
         reviews > 0 ? knownReviews * 100 / reviews : 0},
        {QStringLiteral("boxes"), boxes},
        {QStringLiteral("streak"), alive ? m_flashStreak : 0},
        {QStringLiteral("bestStreak"), m_flashBestStreak},
        {QStringLiteral("nextDue"), nextDue}});
}
namespace {
QVariant spokenMap(const QPair<QString, QString>& form) {
    return QVariant(QVariantMap{
        {QStringLiteral("word"), form.first},
        {QStringLiteral("roman"), form.second},
        {QStringLiteral("known"), !form.first.isEmpty()}});
}
} // namespace
QVariant TranslateBackend::ordinalWord(qint64 value,
                                       const QString& lang) const {
    return spokenMap(validLang(lang) ? ordinalForm(value, lang)
                                     : QPair<QString, QString>());
}
QVariant TranslateBackend::decimalWord(const QString& text,
                                       const QString& lang) const {
    return spokenMap(decimalForm(text, lang));
}
QVariant TranslateBackend::fractionWord(const QString& text,
                                        const QString& lang) const {
    return spokenMap(fractionForm(text, lang));
}
QVariant TranslateBackend::timeWord(const QString& text,
                                    const QString& lang) const {
    return spokenMap(timeForm(text, lang));
}
QVariant TranslateBackend::dateWord(const QString& text,
                                    const QString& lang) const {
    return spokenMap(dateForm(text, lang));
}
QVariant TranslateBackend::unitWord(const QString& text,
                                    const QString& lang) const {
    return spokenMap(unitForm(text, lang));
}
QString TranslateBackend::ipaFor(const QString& word) const {
    return ipaTable().value(word.trimmed().toLower());
}
QVariant TranslateBackend::exampleFor(const QString& word) const {
    const QStringList row =
        exampleTable().value(word.trimmed().toLower());
    if (row.size() < 4) return QVariant(QVariantMap());
    return QVariant(QVariantMap{{QStringLiteral("en"), row[0]},
        {QStringLiteral("hi"), row[1]},
        {QStringLiteral("mr"), row[2]},
        {QStringLiteral("roman"), row[3]}});
}
QVariant TranslateBackend::alternativesFor(const QString& word,
                                           const QString& lang) const {
    QVariantList out;
    const QString w = word.trimmed().toLower();
    if (w.isEmpty() || !validLang(lang)) return QVariant(out);
    auto it = indexFor(lang).constFind(w);
    if (it == indexFor(lang).constEnd()) return QVariant(out);
    const Entry& self = entries()[it.value()];
    const QString gloss = lang == QStringLiteral("en") ? self.hi
        : lang == QStringLiteral("hi") ? self.en : self.en;
    QSet<QString> seen{w};
    for (const Entry& e : entries()) {
        const QString form = field(e, lang);
        const QString g = lang == QStringLiteral("en") ? e.hi : e.en;
        if (g != gloss || seen.contains(form.toLower())) continue;
        seen.insert(form.toLower());
        out << form;
        if (out.size() >= 4) break;
    }
    return QVariant(out);
}

QVariant TranslateBackend::verbForms(const QString& word) const {
    QString base = word.trimmed().toLower();
    if (!verbTable().contains(base)) {
        // A past/participle form resolves to its base (went -> go).
        const QString root = irregularForms().value(base);
        if (!root.isEmpty() && verbTable().contains(root))
            base = root;
        else
            return QVariant(QVariantMap{
                {QStringLiteral("known"), false}});
    }
    const QStringList& f = verbTable().value(base);
    const QPair<QString, QString> hi =
        wordForm(base, QStringLiteral("hi"));
    const QPair<QString, QString> mr =
        wordForm(base, QStringLiteral("mr"));
    return QVariant(QVariantMap{
        {QStringLiteral("known"), true},
        {QStringLiteral("base"), base},
        {QStringLiteral("past"), f[0]},
        {QStringLiteral("participle"), f[1]},
        {QStringLiteral("ing"), f[2]},
        {QStringLiteral("third"), f[3]},
        {QStringLiteral("hi"), hi.first},
        {QStringLiteral("roman"), hi.second},
        {QStringLiteral("mr"), mr.first},
        {QStringLiteral("mrRoman"), mr.second}});
}
QVariant TranslateBackend::adjectiveForms(
    const QString& word) const {
    QString base = word.trimmed().toLower();
    if (!adjectiveTable().contains(base)) {
        const QString root = irregularForms().value(base);
        if (!root.isEmpty() && adjectiveTable().contains(root))
            base = root;
        else
            return QVariant(QVariantMap{
                {QStringLiteral("known"), false}});
    }
    const QStringList& f = adjectiveTable().value(base);
    const QPair<QString, QString> hi =
        wordForm(base, QStringLiteral("hi"));
    const QPair<QString, QString> mr =
        wordForm(base, QStringLiteral("mr"));
    return QVariant(QVariantMap{
        {QStringLiteral("known"), true},
        {QStringLiteral("base"), base},
        {QStringLiteral("comparative"), f[0]},
        {QStringLiteral("superlative"), f[1]},
        {QStringLiteral("hi"), hi.first},
        {QStringLiteral("roman"), hi.second},
        {QStringLiteral("mr"), mr.first},
        {QStringLiteral("mrRoman"), mr.second}});
}
QVariant TranslateBackend::antonymFor(const QString& word) const {
    const QString w = word.trimmed().toLower();
    for (const auto& pair : antonymPairs()) {
        QString other;
        if (pair.first == w) other = pair.second;
        else if (pair.second == w) other = pair.first;
        else continue;
        const QPair<QString, QString> hi =
            wordForm(other, QStringLiteral("hi"));
        const QPair<QString, QString> mr =
            wordForm(other, QStringLiteral("mr"));
        if (hi.first.isEmpty()) continue;
        return QVariant(QVariantMap{
            {QStringLiteral("known"), true},
            {QStringLiteral("word"), w},
            {QStringLiteral("antonym"), other},
            {QStringLiteral("hi"), hi.first},
            {QStringLiteral("roman"), hi.second},
            {QStringLiteral("mr"), mr.first},
            {QStringLiteral("mrRoman"), mr.second}});
    }
    return QVariant(QVariantMap{{QStringLiteral("known"), false}});
}
QVariant TranslateBackend::synonymsFor(const QString& word) const {
    QVariantList out;
    const QString w = word.trimmed().toLower();
    for (const QStringList& group : synonymGroups()) {
        if (!group.contains(w)) continue;
        for (const QString& member : group) {
            if (member == w) continue;
            const QPair<QString, QString> hi =
                wordForm(member, QStringLiteral("hi"));
            const QPair<QString, QString> mr =
                wordForm(member, QStringLiteral("mr"));
            if (hi.first.isEmpty()) continue;
            out << QVariantMap{
                {QStringLiteral("en"), member},
                {QStringLiteral("hi"), hi.first},
                {QStringLiteral("roman"), hi.second},
                {QStringLiteral("mr"), mr.first},
                {QStringLiteral("mrRoman"), mr.second}};
        }
    }
    return QVariant(out);
}
// Reverse quiz: a stored Hindi/Marathi gloss as the prompt,
// four English options (the real headword plus three stored
// distractors whose gloss in that language differs, so exactly
// one option is right). Deterministic per seed — the same
// seed always asks the same question, which the harness and
// a resumed session both rely on. Nothing is generated.
QVariant TranslateBackend::quizQuestion(qint64 seed,
                                        const QString& lang) const {
    if (lang != QStringLiteral("hi")
        && lang != QStringLiteral("mr"))
        return QVariant(QVariantMap());
    // Single-word entries only: phrases make poor options.
    QVector<int> pool;
    for (int i = 0; i < entries().size(); ++i)
        if (!entries()[i].en.contains(QLatin1Char(' ')))
            pool << i;
    if (pool.size() < 4) return QVariant(QVariantMap());
    quint64 state = quint64(seed) * 6364136223846793005ULL
        + 1442695040888963407ULL;
    auto nextRand = [&state]() {
        state = state * 6364136223846793005ULL
            + 1442695040888963407ULL;
        return quint32(state >> 33);
    };
    const Entry& answer =
        entries()[pool[nextRand() % quint32(pool.size())]];
    const QString prompt = field(answer, lang);
    QStringList options{answer.en};
    QSet<QString> usedGloss{prompt};
    int guard = 0;
    while (options.size() < 4 && guard++ < 500) {
        const Entry& cand =
            entries()[pool[nextRand() % quint32(pool.size())]];
        if (options.contains(cand.en)
            || usedGloss.contains(field(cand, lang)))
            continue;
        usedGloss.insert(field(cand, lang));
        options << cand.en;
    }
    if (options.size() < 4) return QVariant(QVariantMap());
    // Fisher-Yates with the same seeded stream.
    for (int i = int(options.size()) - 1; i > 0; --i) {
        const int j = int(nextRand() % quint32(i + 1));
        options.swapItemsAt(i, j);
    }
    return QVariant(QVariantMap{
        {QStringLiteral("prompt"), prompt},
        {QStringLiteral("roman"), romanOf(answer, lang)},
        {QStringLiteral("lang"), lang},
        {QStringLiteral("options"), options},
        {QStringLiteral("answer"),
         int(options.indexOf(answer.en))},
        {QStringLiteral("en"), answer.en},
        {QStringLiteral("hi"), answer.hi},
        {QStringLiteral("mr"), answer.mr}});
}
QVariant TranslateBackend::possessiveTable() const {
    QVariantList out;
    for (const QString& en :
         {QStringLiteral("my"), QStringLiteral("mine"),
          QStringLiteral("your"), QStringLiteral("yours"),
          QStringLiteral("his"), QStringLiteral("hers"),
          QStringLiteral("ours"), QStringLiteral("theirs")}) {
        const QPair<QString, QString> hi =
            wordForm(en, QStringLiteral("hi"));
        const QPair<QString, QString> mr =
            wordForm(en, QStringLiteral("mr"));
        if (hi.first.isEmpty()) continue;
        out << QVariantMap{{QStringLiteral("en"), en},
                           {QStringLiteral("hi"), hi.first},
                           {QStringLiteral("roman"), hi.second},
                           {QStringLiteral("mr"), mr.first},
                           {QStringLiteral("mrRoman"), mr.second}};
    }
    return QVariant(out);
}
QVariant TranslateBackend::negationInfo(const QString& text,
                                        const QString& from,
                                        const QString& to) const {
    static const QHash<QString, QStringList> markers = {
        {QStringLiteral("en"),
         {QStringLiteral("not"), QStringLiteral("no"),
          QStringLiteral("never"), QStringLiteral("nothing"),
          QStringLiteral("nobody"), QStringLiteral("nowhere")}},
        {QStringLiteral("hi"),
         {QString::fromUtf8("नहीं"), QString::fromUtf8("मत"),
          QStringLiteral("nahin"), QStringLiteral("mat")}},
        {QStringLiteral("mr"),
         {QString::fromUtf8("नाही"), QString::fromUtf8("नको"),
          QStringLiteral("naahi"), QStringLiteral("noko")}},
    };
    QStringList found;
    const QStringList tokens = text.toLower().split(
        QRegularExpression(QStringLiteral(
            "[\\s.,!?;:\"']+")),
        Qt::SkipEmptyParts);
    for (const QString& token : tokens) {
        if (markers.value(from).contains(token)
            && !found.contains(token))
            found << token;
        if (from == QStringLiteral("en")
            && token.endsWith(QStringLiteral("n't"))
            && !found.contains(token))
            found << token;
    }
    // The stored negation words in the target language, for the
    // helper chip — the sentence itself is never rewritten.
    QVariantList words;
    for (const QString& en :
         {QStringLiteral("not"), QStringLiteral("no"),
          QStringLiteral("never"), QStringLiteral("nothing"),
          QStringLiteral("nobody"), QStringLiteral("nowhere")}) {
        const QPair<QString, QString> form = wordForm(en, to);
        if (form.first.isEmpty()) continue;
        words << QVariantMap{{QStringLiteral("en"), en},
                             {QStringLiteral("form"), form.first},
                             {QStringLiteral("roman"), form.second}};
    }
    return QVariant(QVariantMap{
        {QStringLiteral("negated"), !found.isEmpty()},
        {QStringLiteral("markers"), found},
        {QStringLiteral("words"), words}});
}
QString TranslateBackend::convertDigits(const QString& text,
                                        bool toDevanagari) const {
    QString out = text;
    for (QChar& c : out) {
        if (toDevanagari && c >= QLatin1Char('0')
            && c <= QLatin1Char('9'))
            c = QChar(char16_t(0x0966 + c.digitValue()));
        else if (!toDevanagari && c.unicode() >= 0x0966
                 && c.unicode() <= 0x096F)
            c = QChar(char16_t(u'0' + (c.unicode() - 0x0966)));
    }
    return out;
}
QVariant TranslateBackend::translateAll(const QString& text,
                                        const QString& from) const {
    QVariantList out;
    if (!validLang(from)) return QVariant(out);
    for (const QString& lang : {QStringLiteral("en"),
                                QStringLiteral("hi"),
                                QStringLiteral("mr")}) {
        if (lang == from) continue;
        const QVariantMap r = translateEx(text, from, lang).toMap();
        out << QVariantMap{{QStringLiteral("lang"), lang},
            {QStringLiteral("result"), r.value("result")},
            {QStringLiteral("roman"), r.value("roman")},
            {QStringLiteral("known"), r.value("known")},
            {QStringLiteral("total"), r.value("total")}};
    }
    return QVariant(out);
}
namespace {
QVariantMap entryMap(const Entry& e) {
    return QVariantMap{{QStringLiteral("en"), e.en},
        {QStringLiteral("hi"), e.hi}, {QStringLiteral("mr"), e.mr},
        {QStringLiteral("roman"), e.roman},
        {QStringLiteral("mrRoman"), e.mrRoman},
        {QStringLiteral("ipa"), ipaTable().value(e.en.toLower())}};
}
// Single-word entries only: a word of the day, not a phrase.
QVector<int> singleWordIndexes() {
    QVector<int> out;
    const auto& list = entries();
    for (int i = 0; i < list.size(); ++i)
        if (!list[i].en.contains(QLatin1Char(' '))) out << i;
    return out;
}
} // namespace
QVariant TranslateBackend::wordOfDay() const {
    const QVector<int> singles = singleWordIndexes();
    if (singles.isEmpty()) return QVariant(QVariantMap());
    // Days since epoch pick the entry: same all day, different
    // tomorrow, no randomness or network involved.
    const qint64 days =
        QDateTime::currentDateTime().date().toJulianDay();
    QVariantMap row = entryMap(entries()[singles[int(
        days % singles.size())]]);
    row[QStringLiteral("date")] =
        QDateTime::currentDateTime().date().toString(
            Qt::ISODate);
    return QVariant(row);
}
QVariant TranslateBackend::randomEntry(qint64 seed) const {
    const QVector<int> singles = singleWordIndexes();
    if (singles.isEmpty()) return QVariant(QVariantMap());
    // SplitMix-style hash of the seed: deterministic for a
    // given seed (the UI seeds from the clock), no <random>
    // state to persist.
    quint64 x = quint64(seed) + 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    x ^= x >> 31;
    return QVariant(entryMap(
        entries()[singles[int(x % quint64(singles.size()))]]));
}
QVariant TranslateBackend::unknownWords(const QString& text,
                                        const QString& from) const {
    QVariantList out;
    if (!validLang(from)) return QVariant(out);
    // Any target works: unknown-ness depends only on `from`.
    const QString to = from == QStringLiteral("en")
        ? QStringLiteral("hi") : QStringLiteral("en");
    const QVariantMap r = translateEx(text, from, to).toMap();
    QHash<QString, int> counts;
    QStringList order;
    for (const QVariant& v : r.value("words").toList()) {
        const QVariantMap w = v.toMap();
        if (w.value("known").toBool()) continue;
        QString core = w.value("source").toString();
        core.remove(QRegularExpression(
            QStringLiteral("^[\"'(“‘«]+")));
        core.remove(QRegularExpression(
            QStringLiteral("[.,!?;:\"'।॥”’]+$")));
        const QString key = core.toLower();
        if (key.isEmpty()) continue;
        if (!counts.contains(key)) order << core;
        counts[key] = counts.value(key) + 1;
    }
    for (const QString& word : order)
        out << QVariantMap{{QStringLiteral("word"), word},
            {QStringLiteral("count"),
             counts.value(word.toLower())},
            {QStringLiteral("suggestions"),
             corrections(word, from)}};
    return QVariant(out);
}
QVariant TranslateBackend::textStats(const QString& text) const {
    const QString trimmed = text.trimmed();
    const int words = trimmed.isEmpty() ? 0
        : int(trimmed.split(QRegularExpression(
                                QStringLiteral("\\s+")),
                            Qt::SkipEmptyParts).size());
    int sentences = 0;
    for (QChar c : text)
        if (c == QLatin1Char('.') || c == QLatin1Char('!')
            || c == QLatin1Char('?') || c.unicode() == 0x0964)
            ++sentences;
    if (sentences == 0 && words > 0) sentences = 1;
    int noSpaces = 0;
    for (QChar c : text) if (!c.isSpace()) ++noSpaces;
    int paragraphs = 0;
    for (const QString& block : text.split(
             QRegularExpression(QStringLiteral("\\n\\s*\\n"))))
        if (!block.trimmed().isEmpty()) ++paragraphs;
    return QVariant(QVariantMap{
        {QStringLiteral("characters"), int(text.size())},
        {QStringLiteral("charactersNoSpaces"), noSpaces},
        {QStringLiteral("words"), words},
        {QStringLiteral("sentences"), sentences},
        {QStringLiteral("paragraphs"), paragraphs},
        // Reading-time estimate at 180 words per minute,
        // labelled an estimate in the UI.
        {QStringLiteral("readingSeconds"),
         words == 0 ? 0 : qMax(1, (words * 60 + 179) / 180)},
        {QStringLiteral("lines"),
         text.isEmpty() ? 0
                        : int(text.count(QLatin1Char('\n'))) + 1}});
}
QVariant TranslateBackend::dictionaryStats() const {
    int phrases = 0, distinctMr = 0;
    for (const Entry& e : entries()) {
        if (e.en.contains(QLatin1Char(' '))) ++phrases;
        if (e.mr != e.hi) ++distinctMr;
    }
    return QVariant(QVariantMap{
        {QStringLiteral("entries"), entryCount()},
        {QStringLiteral("phrases"), phrases},
        {QStringLiteral("distinctMarathi"), distinctMr},
        {QStringLiteral("glossary"), glossaryCount()},
        {QStringLiteral("ipa"), int(ipaTable().size())},
        {QStringLiteral("examples"),
         int(exampleTable().size())},
        {QStringLiteral("verbs"), int(verbTable().size())},
        {QStringLiteral("adjectives"),
         int(adjectiveTable().size())},
        {QStringLiteral("antonymPairs"),
         int(antonymPairs().size())},
        {QStringLiteral("synonymGroups"),
         int(synonymGroups().size())},
        {QStringLiteral("phrasebookCategories"),
         int(phrasebookCategories().toList().size())}});
}
QVariant TranslateBackend::searchList(const QString& kind,
                                      const QString& query) const {
    const QVariantList& list = kind == QStringLiteral("favourites")
        ? m_favourites : m_history;
    const QString q = query.trimmed().toLower();
    QVariantList out;
    for (int i = 0; i < list.size(); ++i) {
        QVariantMap m = list[i].toMap();
        if (!q.isEmpty()
            && !m.value("source").toString().toLower().contains(q)
            && !m.value("target").toString().toLower().contains(q))
            continue;
        m[QStringLiteral("origIndex")] = i;
        out << m;
    }
    return QVariant(out);
}
QVariant TranslateBackend::importList(const QString& kind,
                                      const QString& text) {
    QVariantList& list = kind == QStringLiteral("favourites")
        ? m_favourites : m_history;
    int added = 0, skipped = 0;
    auto langOf = [](const QString& name) {
        const QString n = name.trimmed().toLower();
        if (n == QStringLiteral("hindi")
            || n == QStringLiteral("hi"))
            return QStringLiteral("hi");
        if (n == QStringLiteral("marathi")
            || n == QStringLiteral("mr"))
            return QStringLiteral("mr");
        if (n == QStringLiteral("english")
            || n == QStringLiteral("en"))
            return QStringLiteral("en");
        return QString();
    };
    auto addRow = [&](const QString& from, const QString& to,
                      const QString& source,
                      const QString& target) {
        if (from.isEmpty() || to.isEmpty() || from == to
            || source.trimmed().isEmpty()
            || target.trimmed().isEmpty()) {
            ++skipped;
            return;
        }
        for (const QVariant& v : list) {
            const QVariantMap m = v.toMap();
            if (m.value("source").toString() == source.trimmed()
                && m.value("from").toString() == from
                && m.value("to").toString() == to) {
                ++skipped; // already kept, never duplicated
                return;
            }
        }
        list << QVariantMap{
            {QStringLiteral("source"), source.trimmed()},
            {QStringLiteral("target"), target.trimmed()},
            {QStringLiteral("from"), from},
            {QStringLiteral("to"), to},
            {QStringLiteral("at"),
             QDateTime::currentMSecsSinceEpoch()}};
        ++added;
    };
    // TSV shape from exportList(kind, "tsv").
    bool sawTsv = false;
    for (const QString& line : text.split(QLatin1Char('\n'))) {
        if (!line.contains(QLatin1Char('\t'))) continue;
        sawTsv = true;
        if (line.startsWith(QLatin1Char('#'))) continue;
        const QStringList parts = line.split(QLatin1Char('\t'));
        if (parts.size() < 4) { ++skipped; continue; }
        addRow(langOf(parts[0]), langOf(parts[1]), parts[2],
               parts.mid(3).join(QLatin1Char('\t')));
    }
    if (!sawTsv) {
        // Text-block shape: "English: ...\nHindi: ..." pairs.
        static const QRegularExpression pairRe(QStringLiteral(
            "^(English|Hindi|Marathi):\\s*(.+)$"));
        QString from, source;
        for (const QString& line :
             text.split(QLatin1Char('\n'))) {
            const QRegularExpressionMatch m =
                pairRe.match(line.trimmed());
            if (!m.hasMatch()) continue;
            if (from.isEmpty()) {
                from = langOf(m.captured(1));
                source = m.captured(2);
            } else {
                addRow(from, langOf(m.captured(1)), source,
                       m.captured(2));
                from.clear(); source.clear();
            }
        }
        if (!from.isEmpty()) ++skipped;
    }
    const int cap = kind == QStringLiteral("favourites") ? 100 : 50;
    while (list.size() > cap) list.removeLast();
    if (added > 0) { save(); emit changed(); }
    return QVariant(QVariantMap{{QStringLiteral("added"), added},
                                {QStringLiteral("skipped"),
                                 skipped}});
}
QVariant TranslateBackend::gradeFlashcardQuality(
    const QString& source, const QString& from,
    const QString& to, int quality) {
    if (quality != 1) // 0 unknown, 2 known: the Leitner path
        return gradeFlashcard(source, from, to, quality >= 2);
    // Hard: remembered with effort — same box, back tomorrow,
    // counted as seen but not as known.
    const QString key = flashKey(source, from, to);
    QVariantMap st = m_flashcards.value(key).toMap();
    const qint64 due = QDateTime::currentMSecsSinceEpoch()
        + 24LL * 60 * 60 * 1000;
    st[QStringLiteral("due")] = double(due);
    st[QStringLiteral("seen")] = st.value("seen").toInt() + 1;
    st[QStringLiteral("hard")] = st.value("hard").toInt() + 1;
    m_flashcards[key] = st;
    noteFlashGrade();
    save(); emit changed();
    return QVariant(QVariantMap{
        {QStringLiteral("box"), st.value("box").toInt()},
        {QStringLiteral("due"), due}});
}
void TranslateBackend::resetFlashcards() {
    if (m_flashcards.isEmpty() && m_flashStreak == 0) return;
    m_flashcards.clear();
    m_flashStreak = 0;
    m_flashBestStreak = 0;
    m_flashLastDay.clear();
    save(); emit changed();
}
QString TranslateBackend::exportFlashcards() const {
    // TSV: source, target, from, to, box, due (ISO), seen,
    // known, hard — one card per line, card text through
    // tsvCell() so rows stay parseable and formula-safe.
    QStringList lines{QStringLiteral(
        "# source\ttarget\tfrom\tto\tbox\tdue\tseen\tknown\thard")};
    for (const QVariant& v : m_favourites) {
        const QVariantMap m = v.toMap();
        const QVariantMap st = m_flashcards
            .value(flashKey(m.value("source").toString(),
                            m.value("from").toString(),
                            m.value("to").toString()))
            .toMap();
        const qint64 due = qint64(st.value("due").toDouble());
        lines << QStringList{
            tsvCell(m.value("source").toString()),
            tsvCell(m.value("target").toString()),
            tsvCell(m.value("from").toString()),
            tsvCell(m.value("to").toString()),
            QString::number(st.value("box").toInt()),
            due > 0 ? QDateTime::fromMSecsSinceEpoch(due)
                          .toString(Qt::ISODate)
                    : QString(),
            QString::number(st.value("seen").toInt()),
            QString::number(st.value("known").toInt()),
            QString::number(st.value("hard").toInt())}
                     .join(QLatin1Char('\t'));
    }
    return lines.join(QLatin1Char('\n'))
        + (m_favourites.isEmpty() ? QString()
                                  : QStringLiteral("\n"));
}

namespace {
// Translate helper tools are never PATH-resolved (security
// batches 49-51): a ~/.local/bin shadow first on PATH could run
// arbitrary code in the user session, read everything handed to
// the tool (spoken text, OCR images, microphone audio), and
// fake the result (speech, OCR text, transcript).
// Trusted system dirs only, re-resolved at each call; a
// temp-dir fake is accepted ONLY under explicit
// GLASS_TRANSLATE_TEST_HARNESS=1 (harnesses cannot write
// /usr/bin); a home shadow never is. Absent from trusted dirs
// = honest not-installed error, never a fake result.
bool exeIsHarnessFake(const QString& exe) {
    return exe.startsWith(QStringLiteral("/tmp/"))
        || exe.startsWith(QStringLiteral("/var/tmp/"))
        || exe.startsWith(QStringLiteral("/dev/shm/"));
}
QString trustedTranslateTool(const QString& name) {
    if (qEnvironmentVariable("GLASS_TRANSLATE_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon =
                QFileInfo(found).canonicalFilePath();
            if (exeIsHarnessFake(canon)) return canon;
        }
    }
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
        const QString cand =
            QLatin1String(d) + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}
QProcessEnvironment scrubbedEnvironment() {
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "BASHOPTS", "IFS", "CDPATH",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
                            "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH",
                            "GLIBC_TUNABLES", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR",
                            // batch112: spd-say speech-server
                            // steering (batch100 shell/Settings/
                            // Store twin) -- a planted address
                            // steered spoken text to a fake
                            // speech server; unset = session
                            // speech-dispatcher defaults.
                            "SPEECHD_ADDRESS", "SPEECHD_HOST",
                            "SPEECHD_PORT"})
        env.remove(QLatin1String(key));
    env.insert(QStringLiteral("PATH"), QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin"));
    return env;
}
} // namespace

// --- Listen (spoken output) -------------------------------------
// The speech process is owned, not detached: its lifetime is the
// utterance (spd-say -w, espeak blocks), so `speaking` is real
// and Stop actually stops. Failures land in error, shown in the
// window; nothing here claims speech happened when it did not.
namespace {
QStringList findSpeechTools() {
    QStringList tools;
    for (const QString& tool : GlassSpeech::toolCandidates()) {
        const QString exe = trustedTranslateTool(tool);
        if (!exe.isEmpty()) tools << exe;
    }
    return tools;
}
} // namespace
bool TranslateBackend::speechAvailable() const {
    return !findSpeechTools().isEmpty();
}
bool TranslateBackend::speaking() const {
    return m_speech && m_speech->state() != QProcess::NotRunning;
}
void TranslateBackend::endSpeech(bool tellTool) {
    if (!m_speech) return;
    QProcess* proc = m_speech;
    m_speech = nullptr;
    m_speechStopping = true;
    if (proc->state() != QProcess::NotRunning) proc->kill();
    if (tellTool
        && QFileInfo(m_speechTool).fileName()
               == QStringLiteral("spd-say")) {
        // Killing our spd-say -w client does not cancel a
        // message already queued in speech-dispatcher; only
        // spd-say -S does (espeak needs no stop command: the
        // kill above ends the blocking process itself). The
        // stop command is owned and awaited, never detached
        // unchecked: a stop that cannot be confirmed must not
        // read as stopped while queued speech may continue.
        // Re-resolve like speak does: the stored path is never
        // re-run on trust, same scrubbed environment, and no
        // env-inheriting fallback runs in its place.
        const QString exe =
            trustedTranslateTool(QStringLiteral("spd-say"));
        const GlassSpeech::Command stop =
            GlassSpeech::stopCommandFor(exe);
        if (!stop.isValid()) {
            m_error = tr("spd-say is no longer available to tell "
                         "to stop, so queued speech may "
                         "continue.");
            emit changed();
        } else {
            QProcess stopProc;
            stopProc.setProgram(stop.program);
            stopProc.setArguments(stop.arguments);
            stopProc.setProcessEnvironment(scrubbedEnvironment());
            stopProc.start();
            if (!stopProc.waitForStarted(2000)) {
                m_error = tr("spd-say could not be started to "
                             "stop speech, so queued speech may "
                             "continue.");
                emit changed();
            } else if (!stopProc.waitForFinished(2000)) {
                stopProc.kill();
                stopProc.waitForFinished(500);
                m_error = tr("spd-say did not confirm stopping, "
                             "so queued speech may continue.");
                emit changed();
            } else if (stopProc.exitStatus()
                           != QProcess::NormalExit
                       || stopProc.exitCode() != 0) {
                m_error = tr("spd-say could not be told to stop "
                             "(code %1), so queued speech may "
                             "continue.")
                              .arg(stopProc.exitCode());
                emit changed();
            }
        }
    }
    m_speechTool.clear();
    if (!m_speakingSide.isEmpty()) {
        m_speakingSide.clear();
        emit speechChanged();
    }
}
void TranslateBackend::stopSpeaking() { endSpeech(true); }
bool TranslateBackend::speak(const QString& text, const QString& lang,
                             const QString& side) {
    if (GlassSpeech::spokenText(text).isEmpty()) return false;
    const QStringList tools = findSpeechTools();
    if (tools.isEmpty()) {
        m_error = tr("No speech tool is installed, so Listen cannot "
                     "speak. Install speech-dispatcher or espeak "
                     "from the Store, then try again.");
        emit changed();
        emit speechChanged(); // speechAvailable re-reads as false
        return false;
    }
    endSpeech(false); // replace any current utterance
    m_speechStopping = false;
    m_error.clear();
    emit changed();
    startSpeechAttempt(text, lang, side, tools, 0);
    emit speechChanged();
    return true;
}
void TranslateBackend::startSpeechAttempt(const QString& text,
                                          const QString& lang,
                                          const QString& side,
                                          const QStringList& tools,
                                          int index) {
    const QString tool = tools.value(index);
    const GlassSpeech::Command cmd =
        GlassSpeech::commandFor(tool, text, lang);
    if (!cmd.isValid()) {
        // Known candidates + non-empty text always build a
        // command; treat anything else like a launch failure.
        if (index + 1 < tools.size()) {
            startSpeechAttempt(text, lang, side, tools, index + 1);
            return;
        }
        m_speech = nullptr;
        m_speechTool.clear();
        m_speakingSide.clear();
        m_error = tr("%1 could not be started, so nothing was "
                     "spoken.")
                      .arg(QFileInfo(tool).fileName());
        emit changed();
        emit speechChanged();
        return;
    }
    QProcess* proc = new QProcess(this);
    m_speech = proc;
    m_speechTool = tool;
    m_speakingSide = side;
    connect(proc, &QProcess::finished, this,
            [this, proc, tool](int exitCode, QProcess::ExitStatus status) {
                const bool current = (m_speech == proc);
                proc->deleteLater();
                if (!current) return; // replaced or stopped already
                m_speech = nullptr;
                m_speechTool.clear();
                m_speakingSide.clear();
                // No fallback here: the tool started and may
                // have spoken part of the text, so retrying on
                // the next tool could speak it twice. Only a
                // launch failure (FailedToStart, below) falls
                // through, like the detached speakers (batch63).
                if (!m_speechStopping
                    && (status != QProcess::NormalExit || exitCode != 0)) {
                    m_error = tr("%1 exited with an error (code %2), "
                                 "so the text may not have been spoken.")
                                  .arg(QFileInfo(tool).fileName())
                                  .arg(exitCode);
                    emit changed();
                }
                emit speechChanged();
            });
    connect(proc, &QProcess::errorOccurred, this,
            [this, proc, tool, text, lang, side, tools, index](
                QProcess::ProcessError error) {
                if (error != QProcess::FailedToStart || m_speech != proc)
                    return; // stopped/replaced: no fallback
                proc->deleteLater();
                if (index + 1 < tools.size()) {
                    // Present but broken (e.g. spd-say whose
                    // interpreter/daemon is gone): try the next
                    // speech tool instead of staying silent
                    // while a working espeak is installed. The
                    // speaking side carries over unchanged.
                    qWarning("glass-translate: speech tool \"%s\" failed to start, trying next speech tool",
                             qPrintable(QFileInfo(tool).fileName()));
                    startSpeechAttempt(text, lang, side, tools,
                                       index + 1);
                    emit speechChanged();
                    return;
                }
                m_speech = nullptr;
                m_speechTool.clear();
                m_speakingSide.clear();
                m_error = tr("%1 could not be started, so nothing was "
                             "spoken.")
                              .arg(QFileInfo(tool).fileName());
                emit changed();
                emit speechChanged();
            });
    proc->setProcessEnvironment(scrubbedEnvironment());
    proc->start(cmd.program, cmd.arguments);
}

// --- Image OCR ---------------------------------------------------
// The OCR process is owned like the speech one: ocrBusy is the
// real process state, a second image replaces the first read,
// and Cancel kills it. A hung tesseract must not spin ocrBusy
// forever, so a single-shot watchdog (60 s, the Photos
// live-text cap for the same tool) kills only this read-only
// process and reports the timeout honestly; it is stopped on
// finish, FailedToStart and cancel, so it can never fire into
// a later read. Success hands the cleaned text to the UI via
// ocrFinished; failure lands in error and emits no text, so a
// bad read can never wipe what the user already typed.
namespace {
// GLASS_TRANSLATE_OCR_TIMEOUT_MS overrides the 60 s cap (test
// harness / very slow machines); it never changes the result.
int ocrTimeoutMs() {
    bool ok = false;
    const int v = qEnvironmentVariableIntValue(
        "GLASS_TRANSLATE_OCR_TIMEOUT_MS", &ok);
    return ok && v > 0 ? v : 60000;
}
QString findOcrTool() {
    for (const QString& tool : GlassOcr::toolCandidates()) {
        const QString exe = trustedTranslateTool(tool);
        if (!exe.isEmpty()) return exe;
    }
    return QString();
}
} // namespace
bool TranslateBackend::ocrAvailable() const {
    return !findOcrTool().isEmpty();
}
bool TranslateBackend::ocrBusy() const {
    return m_ocr && m_ocr->state() != QProcess::NotRunning;
}
void TranslateBackend::cancelOcr() {
    if (m_ocrTimeout) m_ocrTimeout->stop();
    if (!m_ocr) return;
    QProcess* proc = m_ocr;
    m_ocr = nullptr; // its finished handler now sees itself stale
    if (proc->state() != QProcess::NotRunning) proc->kill();
    emit ocrChanged();
}
bool TranslateBackend::recognizeImage(const QString& pathOrUrl,
                                      const QString& lang) {
    QString path = pathOrUrl.trimmed();
    if (path.startsWith(QStringLiteral("file:")))
        path = QUrl(path).toLocalFile();
    auto refuse = [this](const QString& message) {
        m_error = message;
        emit changed();
        emit ocrChanged(); // ocrAvailable re-reads honestly
        return false;
    };
    if (path.isEmpty() || !QFileInfo::exists(path))
        return refuse(tr("That image could not be found, so no "
                         "text was read from it."));
    if (!GlassOcr::isSupportedImage(path))
        return refuse(tr("“%1” is not an image format that can be "
                         "read (PNG, JPEG, WebP, BMP or TIFF).")
                          .arg(QFileInfo(path).fileName()));
    const QString tool = findOcrTool();
    if (tool.isEmpty())
        return refuse(tr("No OCR tool is installed, so image text "
                         "cannot be read. Install tesseract with "
                         "eng, hin and mar language data, then try "
                         "again."));
    const GlassOcr::Command cmd =
        GlassOcr::commandFor(tool, path, lang);
    if (!cmd.isValid()) return false;
    // Unknown language reads with the tool default (English
    // data); report the language the text was actually read as.
    const QString effectiveLang =
        GlassOcr::languageCode(lang).isEmpty()
            ? QStringLiteral("en")
            : lang.trimmed().toLower();
    cancelOcr(); // replace any read already running
    m_error.clear();
    emit changed();
    QProcess* proc = new QProcess(this);
    m_ocr = proc;
    connect(proc, &QProcess::finished, this,
            [this, proc, effectiveLang](int exitCode,
                                        QProcess::ExitStatus status) {
                const bool current = (m_ocr == proc);
                const QString out = QString::fromUtf8(
                    proc->readAllStandardOutput());
                const QString err = QString::fromUtf8(
                    proc->readAllStandardError());
                proc->deleteLater();
                if (!current) return; // replaced or cancelled
                if (m_ocrTimeout) m_ocrTimeout->stop();
                m_ocr = nullptr;
                if (status != QProcess::NormalExit || exitCode != 0) {
                    const QString missing =
                        GlassOcr::missingLanguage(err);
                    m_error = !missing.isEmpty()
                        ? tr("tesseract has no “%1” language data "
                             "installed, so this image could not "
                             "be read. Install the %1 data, then "
                             "try again.").arg(missing)
                        : tr("tesseract exited with an error "
                             "(code %1), so no text was read "
                             "from that image.").arg(exitCode);
                    emit changed();
                } else if (GlassOcr::cleanText(out).isEmpty()) {
                    m_error = tr("No text was found in that image. "
                                 "Try a sharper, upright image "
                                 "with the text filling more of "
                                 "the frame.");
                    emit changed();
                } else {
                    emit ocrFinished(GlassOcr::cleanText(out),
                                     effectiveLang);
                }
                emit ocrChanged();
            });
    connect(proc, &QProcess::errorOccurred, this,
            [this, proc](QProcess::ProcessError error) {
                if (error != QProcess::FailedToStart || m_ocr != proc)
                    return;
                // No finished() on FailedToStart: stop the
                // watchdog here or it fires into a later read.
                if (m_ocrTimeout) m_ocrTimeout->stop();
                m_ocr = nullptr;
                proc->deleteLater();
                m_error = tr("tesseract could not be started, so "
                             "no text was read from that image.");
                emit changed();
                emit ocrChanged();
            });
    if (!m_ocrTimeout) {
        m_ocrTimeout = new QTimer(this);
        m_ocrTimeout->setSingleShot(true);
        connect(m_ocrTimeout, &QTimer::timeout, this, [this] {
            if (!m_ocr
                || m_ocr->state() == QProcess::NotRunning)
                return;
            QProcess* hung = m_ocr;
            m_ocr = nullptr; // finished handler sees itself stale
            hung->kill(); // read-only tool; nothing was written
            m_error = tr("Reading that image timed out, so no "
                         "text was read from it. Try again, or "
                         "use a smaller image.");
            emit changed();
            emit ocrChanged();
        });
    }
    m_ocrTimeout->start(ocrTimeoutMs());
    proc->setProcessEnvironment(scrubbedEnvironment());
    proc->start(cmd.program, cmd.arguments);
    emit ocrChanged();
    return true;
}

// --- Dictation (speech input) ------------------------------------
// The recorder and recogniser processes are owned like speech
// and OCR: dictationState is the real process state, Stop ends
// the recording and transcribes it, Cancel discards it, and a
// cap stops a forgotten microphone, and a watchdog stops a
// hung recogniser (recording is capped, so transcription of
// it is bounded too). Success hands the cleaned
// transcript to the UI via dictationFinished; failure lands in
// error and emits no text, so a bad recording can never wipe
// what the user already typed. The temp wav is deleted on
// every exit path. Same tools and model locations as shell
// dictation; nothing is downloaded and no model is bundled.
namespace {
// GLASS_TRANSLATE_TRANSCRIBE_TIMEOUT_MS overrides the 5 min
// cap (test harness / very slow machines with a large model);
// it never changes the result. Recording is capped at 60 s,
// so even a large model on a slow CPU finishes well inside.
int transcribeTimeoutMs() {
    bool ok = false;
    const int v = qEnvironmentVariableIntValue(
        "GLASS_TRANSLATE_TRANSCRIBE_TIMEOUT_MS", &ok);
    return ok && v > 0 ? v : 300000;
}
// Every ggml model where shell dictation looks, best first:
// each directory with multilingual models before
// English-only ones. GLASS_DICTATION_MODEL is a test-harness
// override only (security batch566): honoured solely under
// GLASS_TRANSLATE_TEST_HARNESS=1, so leaked session env can
// never shadow the real model or feed whisper-cli an
// arbitrary file. A model must be a regular file either
// way -- a planted FIFO/device symlink would hang or stream
// into the recogniser instead of being refused by name.
QStringList findDictationModels() {
    QStringList models;
    if (qEnvironmentVariable("GLASS_TRANSLATE_TEST_HARNESS")
            == QStringLiteral("1")) {
        const QString env =
            qEnvironmentVariable("GLASS_DICTATION_MODEL");
        if (!env.isEmpty() && QFileInfo(env).isFile())
            models << env;
    }
    const QStringList dirs = {
        QDir::homePath() + QStringLiteral("/.local/share/whisper"),
        QStringLiteral("/usr/share/whisper.cpp"),
        QStringLiteral("/usr/share/whisper")};
    for (const QString& dir : dirs) {
        const QStringList names = GlassDictation::modelCandidates(
            QDir(dir).entryList({QStringLiteral("ggml-*.bin")},
                                QDir::Files, QDir::Name));
        for (const QString& name : names) {
            const QString path = dir + QLatin1Char('/') + name;
            if (QFileInfo(path).isFile()) models << path;
        }
    }
    models.removeDuplicates();
    return models;
}
// First model that can honestly serve `lang`, or empty.
QString findDictationModel(const QString& lang) {
    for (const QString& model : findDictationModels())
        if (GlassDictation::modelSupports(model, lang)) return model;
    return QString();
}
QString dictationLangName(const QString& lang) {
    const QString code = GlassDictation::languageCode(lang);
    if (code == QStringLiteral("hi")) return QStringLiteral("Hindi");
    if (code == QStringLiteral("mr")) return QStringLiteral("Marathi");
    return QStringLiteral("English");
}
// Security batch1020: Settings Privacy > Microphone master OFF
// must stop Translate dictation too. Settings enforces the
// master switch only against the flatpak permission ledger
// (devices/microphone); native Translate never read it, so a
// mic tap spawned pw-record and captured the microphone
// directly, bypassing the portal (batch915 gated Voice Memos
// only). Mirror Settings' privacyMasterOn() exactly: shared
// store first, legacy Settings-local copy second, default on.
bool microphoneMasterOn() {
    const QString key = QStringLiteral(
        "customize/privacy-cap-allow-apps-to-request-app-microphone");
    const QVariant v = GlassWallpaper::sharedGet(key, QVariant());
    if (v.isValid()) return v.toBool();
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-settings"));
    return s.value(QStringLiteral("glass-settings-team1/")
                       + key.mid(10),
                   true)
        .toBool();
}
} // namespace
bool TranslateBackend::dictationAvailable() const {
    return microphoneMasterOn()
        && !trustedTranslateTool(
                GlassDictation::recorderCandidate()).isEmpty()
        && !trustedTranslateTool(
                GlassDictation::recogniserCandidate()).isEmpty()
        && !findDictationModels().isEmpty();
}
void TranslateBackend::setDictationState(const QString& state) {
    if (m_dictationState == state) return;
    m_dictationState = state;
    emit dictationChanged();
}
void TranslateBackend::endDictation(const QString& error) {
    if (m_dictationCap) m_dictationCap->stop();
    // Every exit (finish, FailedToStart, cancel) funnels here,
    // so the watchdog can never fire into a later dictation.
    if (m_dictationTimeout) m_dictationTimeout->stop();
    m_dictation = nullptr;
    m_dictationStopping = false;
    m_dictationLang.clear();
    if (!m_dictationWav.isEmpty()) {
        QFile::remove(m_dictationWav);
        m_dictationWav.clear();
    }
    if (!error.isEmpty()) {
        m_error = error;
        emit changed();
    }
    setDictationState(QStringLiteral("idle"));
    emit dictationChanged(); // availability re-reads honestly
}
bool TranslateBackend::startDictation(const QString& lang) {
    if (m_dictationState != QStringLiteral("idle")) return false;
    auto refuse = [this](const QString& message) {
        m_error = message;
        emit changed();
        emit dictationChanged();
        return false;
    };
    if (!microphoneMasterOn())
        // Master OFF: no tool lookup, no wav, no capture.
        return refuse(tr("Microphone is off in Settings, so "
                         "Translate can't dictate. Turn it on in "
                         "Settings, under Privacy, then try again."));
    const QString recorder = trustedTranslateTool(
        GlassDictation::recorderCandidate());
    const QString recogniser = trustedTranslateTool(
        GlassDictation::recogniserCandidate());
    const QStringList models = findDictationModels();
    QStringList missing;
    if (recorder.isEmpty())
        missing << tr("pw-record (PipeWire)");
    if (recogniser.isEmpty())
        missing << tr("whisper-cli (whisper.cpp)");
    if (models.isEmpty())
        missing << tr("a ggml speech model in "
                      "~/.local/share/whisper");
    if (!missing.isEmpty())
        return refuse(tr("Dictation cannot start: it needs %1. "
                         "Add the missing piece, then try again.")
                          .arg(missing.join(QStringLiteral(", "))));
    const QString model = findDictationModel(lang);
    if (model.isEmpty())
        return refuse(tr("The installed speech model (%1) is "
                         "English-only, so it cannot transcribe "
                         "%2. Add a multilingual ggml model to "
                         "~/.local/share/whisper, then try again.")
                          .arg(QFileInfo(models.first()).fileName(),
                               dictationLangName(lang)));
    // Unknown language records and transcribes as the tool
    // default (English); report the language actually used.
    m_dictationLang = GlassDictation::languageCode(lang).isEmpty()
        ? QStringLiteral("en")
        : lang.trimmed().toLower();
    // Security batch661: the wav holds the user's speech in
    // the shared temp dir, so it must start life as a fresh
    // private file. The old pid-predictable name let another
    // local account pre-plant it in sticky /tmp (where the
    // QFile::remove below could not clear their plant):
    // a world-readable file to copy the speech from, or a
    // symlink pw-record would truncate-write through onto a
    // victim file. QTemporaryFile creates an unpredictable
    // O_EXCL owner-only (0600) regular file; pw-record's
    // truncate-write keeps that inode and mode.
    {
        QTemporaryFile wav(
            QStandardPaths::writableLocation(
                QStandardPaths::TempLocation)
            + QStringLiteral(
                  "/glass-translate-dictation-XXXXXX.wav"));
        wav.setAutoRemove(false);
        if (!wav.open())
            return refuse(tr("Dictation cannot start: no "
                             "private temporary file could be "
                             "created for the recording."));
        m_dictationWav = wav.fileName();
    }
    const GlassDictation::Command cmd =
        GlassDictation::recordCommandFor(recorder, m_dictationWav);
    if (!cmd.isValid()) {
        QFile::remove(m_dictationWav);
        m_dictationWav.clear();
        return false;
    }
    m_error.clear();
    emit changed();
    m_dictationStopping = false;
    QProcess* proc = new QProcess(this);
    m_dictation = proc;
    connect(proc, &QProcess::finished, this,
            [this, proc](int exitCode, QProcess::ExitStatus status) {
                const bool current = (m_dictation == proc);
                proc->deleteLater();
                if (!current) return; // cancelled already
                if (!m_dictationStopping) {
                    // The recorder ended on its own: no
                    // microphone, device error, permission.
                    endDictation(tr(
                        "pw-record could not record from the "
                        "microphone (code %1), so nothing was "
                        "transcribed. Check the microphone, "
                        "then try again.").arg(exitCode));
                    return;
                }
                Q_UNUSED(status);
                transcribeDictation();
            });
    connect(proc, &QProcess::errorOccurred, this,
            [this, proc](QProcess::ProcessError error) {
                if (error != QProcess::FailedToStart
                    || m_dictation != proc)
                    return;
                proc->deleteLater();
                endDictation(tr("pw-record could not be started, "
                                "so nothing was recorded."));
            });
    proc->setProcessEnvironment(scrubbedEnvironment());
    proc->start(cmd.program, cmd.arguments);
    setDictationState(QStringLiteral("recording"));
    if (!m_dictationCap) {
        m_dictationCap = new QTimer(this);
        m_dictationCap->setSingleShot(true);
        connect(m_dictationCap, &QTimer::timeout, this,
                [this] { stopDictation(); });
    }
    m_dictationCap->start(GlassDictation::kMaxRecordingMs);
    return true;
}
void TranslateBackend::stopDictation() {
    if (m_dictationState != QStringLiteral("recording")
        || !m_dictation || m_dictationStopping)
        return;
    m_dictationStopping = true;
    if (m_dictationCap) m_dictationCap->stop();
    QProcess* proc = m_dictation;
    proc->terminate(); // pw-record finalises the wav on SIGTERM
    // A recorder that ignores SIGTERM must not wedge the
    // state; killing it still leaves whatever wav it wrote.
    QTimer::singleShot(3000, this, [this, proc] {
        if (m_dictation == proc
            && proc->state() != QProcess::NotRunning)
            proc->kill();
    });
}
void TranslateBackend::cancelDictation() {
    if (m_dictationState == QStringLiteral("idle")) return;
    QProcess* proc = m_dictation;
    m_dictation = nullptr; // its handler now sees itself stale
    if (proc && proc->state() != QProcess::NotRunning) proc->kill();
    endDictation(QString());
}
void TranslateBackend::transcribeDictation() {
    m_dictation = nullptr;
    m_dictationStopping = false;
    // A wav no bigger than its header captured no audio.
    if (QFileInfo(m_dictationWav).size() <= 44) {
        endDictation(tr("Nothing was heard in that recording, "
                        "so no text was inserted. Try again "
                        "closer to the microphone."));
        return;
    }
    // Re-resolve the recogniser like startDictation does: the
    // path checked at record time is never re-run on trust.
    const QString recogniser = trustedTranslateTool(
        GlassDictation::recogniserCandidate());
    const QString model = findDictationModel(m_dictationLang);
    const GlassDictation::Command cmd =
        GlassDictation::transcribeCommandFor(
            recogniser, model, m_dictationWav, m_dictationLang);
    if (!cmd.isValid()) {
        endDictation(tr("The speech recogniser or its model "
                        "went away mid-dictation, so the "
                        "recording could not be transcribed."));
        return;
    }
    const QString lang = m_dictationLang;
    QProcess* proc = new QProcess(this);
    m_dictation = proc;
    connect(proc, &QProcess::finished, this,
            [this, proc, lang](int exitCode,
                               QProcess::ExitStatus status) {
                const bool current = (m_dictation == proc);
                const QString out = QString::fromUtf8(
                    proc->readAllStandardOutput());
                proc->deleteLater();
                if (!current) return; // cancelled already
                if (status != QProcess::NormalExit || exitCode != 0) {
                    endDictation(tr(
                        "whisper-cli exited with an error "
                        "(code %1), so the recording could not "
                        "be transcribed.").arg(exitCode));
                    return;
                }
                const QString text =
                    GlassDictation::cleanTranscript(out);
                if (text.isEmpty()) {
                    endDictation(tr(
                        "Nothing was heard in that recording, "
                        "so no text was inserted. Try again "
                        "closer to the microphone."));
                    return;
                }
                endDictation(QString());
                emit dictationFinished(text, lang);
            });
    connect(proc, &QProcess::errorOccurred, this,
            [this, proc](QProcess::ProcessError error) {
                if (error != QProcess::FailedToStart
                    || m_dictation != proc)
                    return;
                proc->deleteLater();
                endDictation(tr("whisper-cli could not be "
                                "started, so the recording could "
                                "not be transcribed."));
            });
    if (!m_dictationTimeout) {
        m_dictationTimeout = new QTimer(this);
        m_dictationTimeout->setSingleShot(true);
        connect(m_dictationTimeout, &QTimer::timeout, this,
                [this] {
            if (m_dictationState
                    != QStringLiteral("transcribing")
                || !m_dictation
                || m_dictation->state() == QProcess::NotRunning)
                return;
            QProcess* hung = m_dictation;
            m_dictation = nullptr; // finished sees itself stale
            hung->kill(); // read-only tool; nothing was written
            endDictation(tr(
                "Transcribing that recording timed out, so "
                "no text was inserted. Try again, or use a "
                "smaller speech model."));
        });
    }
    m_dictationTimeout->start(transcribeTimeoutMs());
    proc->setProcessEnvironment(scrubbedEnvironment());
    proc->start(cmd.program, cmd.arguments);
    setDictationState(QStringLiteral("transcribing"));
}

// ---- language catalog + online translation (src/languages.*) ----
QVariant TranslateBackend::languages() const {
    return GlassLanguages::search(QString());
}
QVariant TranslateBackend::searchLanguages(const QString& query) const {
    return GlassLanguages::search(query);
}
QString TranslateBackend::languageName(const QString& code) const {
    return GlassLanguages::nameFor(code);
}
QString TranslateBackend::languageNative(const QString& code) const {
    return GlassLanguages::nativeFor(code);
}
bool TranslateBackend::isOfflineLang(const QString& code) const {
    return GlassLanguages::isOffline(code);
}
void TranslateBackend::cancelOnline() {
    if (!m_onlineReply) return;
    QNetworkReply* reply = m_onlineReply;
    m_onlineReply = nullptr;
    reply->abort();
    reply->deleteLater();
    emit onlineChanged();
}
bool TranslateBackend::translateOnline(const QString& text,
                                       const QString& from,
                                       const QString& to) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) return false;
    if (!GlassLanguages::validPair(from, to)) {
        m_error = tr("That language pair is not available.");
        emit changed();
        return false;
    }
    if (trimmed.size() > 2000) {
        m_error = tr("Online translation is limited to 2000 "
                     "characters at a time — shorten the text "
                     "and try again.");
        emit changed();
        return false;
    }
    cancelOnline(); // a newer request replaces one in flight
    if (!m_net) m_net = new QNetworkAccessManager(this);
    QNetworkRequest request(
        QUrl(GlassLanguages::onlineUrl(trimmed, from, to)));
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("VisionOS-Translate"));
    request.setTransferTimeout(15000);
    // Never downgrade the https request on a redirect, and
    // abort a reply that grows past the body bound instead of
    // buffering it whole (security batch651).
    request.setAttribute(
        QNetworkRequest::RedirectPolicyAttribute,
        QNetworkRequest::NoLessSafeRedirectPolicy);
    m_onlineFrom = from;
    m_onlineTo = to;
    m_onlineReply = m_net->get(request);
    QNetworkReply* onlineReply = m_onlineReply;
    connect(onlineReply, &QNetworkReply::downloadProgress,
            onlineReply,
            [onlineReply](qint64 received, qint64) {
                if (received
                    > GlassLanguages::kMaxOnlineBodyBytes)
                    onlineReply->abort();
            });
    emit onlineChanged();
    connect(m_onlineReply, &QNetworkReply::finished, this, [this] {
        QNetworkReply* reply = m_onlineReply;
        if (!reply) return; // cancelled/replaced already
        m_onlineReply = nullptr;
        const QString from = m_onlineFrom;
        const QString to = m_onlineTo;
        const QByteArray body =
            reply->size() > GlassLanguages::kMaxOnlineBodyBytes
                ? QByteArray()
                : reply->readAll();
        const QNetworkReply::NetworkError err = reply->error();
        const int status = reply->attribute(
            QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        emit onlineChanged();
        if (err != QNetworkReply::NoError || status >= 400) {
            emit onlineFailed(
                status == 429
                    ? tr("The online translation service is "
                         "rate-limiting requests right now. "
                         "Wait a moment and try again.")
                    : tr("Online translation failed — check "
                         "your internet connection and try "
                         "again. Nothing was translated."),
                from, to);
            return;
        }
        const QVariantMap parsed =
            GlassLanguages::parseOnlineResponse(body);
        if (!parsed.value(QStringLiteral("ok")).toBool()) {
            emit onlineFailed(
                parsed.value(QStringLiteral("error")).toString(),
                from, to);
            return;
        }
        emit onlineFinished(
            parsed.value(QStringLiteral("result")).toString(),
            parsed.value(QStringLiteral("detected")).toString(),
            from, to);
    });
    return true;
}
