#include "backend.h"
#include "dictation.h"
#include "ocr.h"
#include "speech.h"
#include <QClipboard>
#include <QDateTime>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <algorithm>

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
bool isPunctOnly(const QString& w) {
    for (QChar c : w) if (c.isLetterOrNumber()) return false;
    return !w.isEmpty();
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
// table (0-20 and the tens) plus hundred/thousand compounds
// (two hundred, दो सौ, दोनशे, ten thousand). Anything else —
// 25, 101, lakh-scale — returns empty rather than an invented
// or half-remembered form; the digit itself still passes
// through in translation, this only adds the spoken word.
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
        {30, {"thirty", "तीस", "tees", "तीस", "tees"}},
        {40, {"forty", "चालीस", "chaalees", "चाळीस", "chaalees"}},
        {50, {"fifty", "पचास", "pachaas", "पन्नास", "pannaas"}},
        {60, {"sixty", "साठ", "saath", "साठ", "saath"}},
        {70, {"seventy", "सत्तर", "sattar", "सत्तर", "sattar"}},
        {80, {"eighty", "अस्सी", "assi", "ऐंशी", "ainshi"}},
        {90, {"ninety", "नब्बे", "nabbe", "नव्वद", "navvad"}},
        {100, {"hundred", "सौ", "sau", "शंभर", "shambhar"}},
        {1000, {"thousand", "हज़ार", "hazaar", "हजार", "hazaar"}},
    };
    auto pick = [&lang](const QStringList& row) {
        if (lang == QStringLiteral("hi")) return qMakePair(row[1], row[2]);
        if (lang == QStringLiteral("mr")) return qMakePair(row[3], row[4]);
        return qMakePair(row[0], QString());
    };
    auto it = table.constFind(n);
    if (it != table.constEnd()) return pick(it.value());
    if (n > 100 && n < 1000 && n % 100 == 0) {
        // Marathi hundreds are fused (दोनशे, तीनशे...), Hindi
        // and English compose (दो सौ, two hundred).
        static const QHash<qint64, QPair<QString, QString>> mrHundreds = {
            {200, {"दोनशे", "donashe"}}, {300, {"तीनशे", "teenshe"}},
            {400, {"चारशे", "chaarshe"}}, {500, {"पाचशे", "paachshe"}},
            {600, {"सहाशे", "sahashe"}}, {700, {"सातशे", "saatshe"}},
            {800, {"आठशे", "aathshe"}}, {900, {"नऊशे", "naushe"}},
        };
        if (lang == QStringLiteral("mr")) return mrHundreds.value(n);
        const auto mult = pick(table.value(n / 100));
        const auto unit = pick(table.value(100));
        return {mult.first + QLatin1Char(' ') + unit.first,
                mult.second.isEmpty() ? QString()
                                      : mult.second + QLatin1Char(' ')
                                            + unit.second};
    }
    if (n > 1000 && n < 100000 && n % 1000 == 0
        && table.contains(n / 1000)) {
        const auto mult = pick(table.value(n / 1000));
        const auto unit = pick(table.value(1000));
        return {mult.first + QLatin1Char(' ') + unit.first,
                mult.second.isEmpty() ? QString()
                                      : mult.second + QLatin1Char(' ')
                                            + unit.second};
    }
    return {};
}
bool validLang(const QString& lang) {
    return lang == QStringLiteral("en") || lang == QStringLiteral("hi")
        || lang == QStringLiteral("mr");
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
    if (validLang(savedFrom) && validLang(savedTo)
        && savedFrom != savedTo) {
        m_savedFrom = savedFrom;
        m_savedTo = savedTo;
    }
    QJsonDocument pairsDoc = QJsonDocument::fromJson(
        st.value(QStringLiteral("recentPairs")).toString().toUtf8());
    for (const QJsonValue& v : pairsDoc.array()) {
        QJsonObject o = v.toObject();
        const QString f = o.value("from").toString();
        const QString t = o.value("to").toString();
        if (validLang(f) && validLang(t) && f != t
            && m_recentPairs.size() < 5)
            m_recentPairs << QVariantMap{{QStringLiteral("from"), f},
                                         {QStringLiteral("to"), t}};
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
}
int TranslateBackend::entryCount() const { return int(entries().size()); }
int TranslateBackend::phraseCount() const {
    int n = 0;
    for (const Entry& e : entries()) if (e.en.contains(QLatin1Char(' '))) ++n;
    return n;
}
QVariant TranslateBackend::translateEx(const QString& text, const QString& from,
                                       const QString& to) const {
    const QString prepared = from == QStringLiteral("en")
        ? expandContractions(text.trimmed()) : text.trimmed();
    QStringList tokens = prepared.split(
        QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    const QHash<QString, int>& idx = indexFor(from);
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
            auto it = idx.constFind(core.toLower());
            if (it == idx.constEnd()) continue;
            const Entry& e = entries()[it.value()];
            QString target = field(e, to);
            if (to == QStringLiteral("en") && target == QStringLiteral("i"))
                target = QStringLiteral("I"); // pronoun, any position
            if (to == QStringLiteral("en") && sentenceStart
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
                {QStringLiteral("derived"), false}};
            sentenceStart = suffix.contains(
                QRegularExpression(QStringLiteral("[.!?।]")));
            ++known; ++total; i += len; matched = true; break;
        }
        if (matched) continue;
        QString raw = tokens[i++];
        if (isPunctOnly(raw)) {
            if (!out.isEmpty()) out.last() += raw;
            else out << raw;
            continue;
        }
        // Numbers, times, dates, money and percents pass through
        // untouched and count as known ("5:30", "19/12/2026",
        // "₹500", "50%"). A plain integer also carries its
        // spoken form in the target language when the number
        // table honestly knows it (5 -> पाच / paach); the digit
        // in the result itself never changes.
        static const QRegularExpression numericToken(QStringLiteral(
            "^[₹$€£]?[0-9][0-9,]*([.:/][0-9]+)*%?$"));
        QString numCore = raw;
        numCore.remove(lead); numCore.remove(trail);
        if (numericToken.match(numCore).hasMatch()) {
            const qsizetype coreAt = raw.indexOf(numCore);
            const QString prefix = coreAt > 0 ? raw.left(coreAt) : QString();
            const QString suffix = raw.mid(coreAt + numCore.size());
            QString digits = numCore;
            digits.remove(QLatin1Char(','));
            bool isInt = false;
            const qint64 value = digits.toLongLong(&isInt);
            const QPair<QString, QString> form =
                isInt ? numberForm(value, to) : QPair<QString, QString>();
            const QPair<QString, QString> srcForm =
                isInt ? numberForm(value, from) : QPair<QString, QString>();
            out << raw;
            romanOut << (!form.second.isEmpty() ? form.second : raw);
            if (!srcForm.second.isEmpty()) sourceRomanOut << srcForm.second;
            if (!form.first.isEmpty())
                numberWords << QVariantMap{
                    {QStringLiteral("value"), value},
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
            for (const QString& stem : stemCandidates(core.toLower())) {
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
    return QVariant(QVariantMap{
        {QStringLiteral("result"), out.join(QLatin1Char(' '))},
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
                                                 ? QStringLiteral("hi") : lang)}};
    }
    // Shortest completion first ("go" -> go, good, goodbye...),
    // dictionary order breaks ties.
    std::stable_sort(out.begin(), out.end(),
                     [](const QVariant& a, const QVariant& b) {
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
    const auto& list = entries();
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
        hits << Hit{bestRank, int(e.en.size()), i,
            QVariantMap{{QStringLiteral("en"), e.en},
                {QStringLiteral("hi"), e.hi}, {QStringLiteral("mr"), e.mr},
                {QStringLiteral("roman"), e.roman},
                {QStringLiteral("mrRoman"), e.mrRoman},
                {QStringLiteral("matched"), matched}}};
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
    if (!validLang(from) || !validLang(to) || from == to) return false;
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
        return lang == QStringLiteral("hi") ? QStringLiteral("Hindi")
             : lang == QStringLiteral("mr") ? QStringLiteral("Marathi")
                                            : QStringLiteral("English");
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
    m_favourites.clear(); save(); emit changed();
}
QVariant TranslateBackend::detectLanguage(const QString& text) const {
    // Characteristic function words separate Hindi from Marathi
    // where the shared vocabulary cannot (है/नहीं/मुझे vs
    // आहे/नाही/मला; hai/nahin vs aahe/naahi). Plain dictionary
    // hits count once, characteristic words three times.
    static const QHash<QString, QSet<QString>> characteristic = {
        {QStringLiteral("hi"),
         {QStringLiteral("है"), QStringLiteral("हैं"),
          QStringLiteral("नहीं"), QStringLiteral("मुझे"),
          QStringLiteral("आप"), QStringLiteral("कैसे"),
          QStringLiteral("क्या"), QStringLiteral("मेरा"),
          QStringLiteral("चाहिए"), QStringLiteral("hai"),
          QStringLiteral("hain"), QStringLiteral("nahin"),
          QStringLiteral("mujhe"), QStringLiteral("aap"),
          QStringLiteral("kaise"), QStringLiteral("kya"),
          QStringLiteral("mera"), QStringLiteral("chaahiye")}},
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
          QStringLiteral("havi")}},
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
    return QVariant(QVariantMap{
        {QStringLiteral("lang"), confident ? best : QString()},
        {QStringLiteral("script"), script},
        {QStringLiteral("score"), bestScore},
        {QStringLiteral("runnerUp"), runnerUp},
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
    clip->setText(text);
    return true;
}
QString TranslateBackend::clipboardText() const {
    QClipboard* clip = QGuiApplication::clipboard();
    return clip ? clip->text() : QString();
}

// --- Listen (spoken output) -------------------------------------
// The speech process is owned, not detached: its lifetime is the
// utterance (spd-say -w, espeak blocks), so `speaking` is real
// and Stop actually stops. Failures land in error, shown in the
// window; nothing here claims speech happened when it did not.
namespace {
QString findSpeechTool() {
    for (const QString& tool : GlassSpeech::toolCandidates()) {
        const QString exe = QStandardPaths::findExecutable(tool);
        if (!exe.isEmpty()) return exe;
    }
    return QString();
}
} // namespace
bool TranslateBackend::speechAvailable() const {
    return !findSpeechTool().isEmpty();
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
    if (tellTool) {
        const GlassSpeech::Command stop =
            GlassSpeech::stopCommandFor(m_speechTool);
        if (stop.isValid())
            QProcess::startDetached(stop.program, stop.arguments);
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
    const QString tool = findSpeechTool();
    if (tool.isEmpty()) {
        m_error = tr("No speech tool is installed, so Listen cannot "
                     "speak. Install speech-dispatcher or espeak "
                     "from the Store, then try again.");
        emit changed();
        emit speechChanged(); // speechAvailable re-reads as false
        return false;
    }
    const GlassSpeech::Command cmd =
        GlassSpeech::commandFor(tool, text, lang);
    if (!cmd.isValid()) return false;
    endSpeech(false); // replace any current utterance
    m_speechStopping = false;
    m_error.clear();
    emit changed();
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
            [this, proc, tool](QProcess::ProcessError error) {
                if (error != QProcess::FailedToStart || m_speech != proc)
                    return;
                m_speech = nullptr;
                m_speechTool.clear();
                m_speakingSide.clear();
                proc->deleteLater();
                m_error = tr("%1 could not be started, so nothing was "
                             "spoken.")
                              .arg(QFileInfo(tool).fileName());
                emit changed();
                emit speechChanged();
            });
    proc->start(cmd.program, cmd.arguments);
    emit speechChanged();
    return true;
}

// --- Image OCR ---------------------------------------------------
// The OCR process is owned like the speech one: ocrBusy is the
// real process state, a second image replaces the first read,
// and Cancel kills it. Success hands the cleaned text to the
// UI via ocrFinished; failure lands in error and emits no text,
// so a bad read can never wipe what the user already typed.
namespace {
QString findOcrTool() {
    for (const QString& tool : GlassOcr::toolCandidates()) {
        const QString exe = QStandardPaths::findExecutable(tool);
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
                m_ocr = nullptr;
                proc->deleteLater();
                m_error = tr("tesseract could not be started, so "
                             "no text was read from that image.");
                emit changed();
                emit ocrChanged();
            });
    proc->start(cmd.program, cmd.arguments);
    emit ocrChanged();
    return true;
}

// --- Dictation (speech input) ------------------------------------
// The recorder and recogniser processes are owned like speech
// and OCR: dictationState is the real process state, Stop ends
// the recording and transcribes it, Cancel discards it, and a
// cap stops a forgotten microphone. Success hands the cleaned
// transcript to the UI via dictationFinished; failure lands in
// error and emits no text, so a bad recording can never wipe
// what the user already typed. The temp wav is deleted on
// every exit path. Same tools and model locations as shell
// dictation; nothing is downloaded and no model is bundled.
namespace {
// Every ggml model where shell dictation looks, best first:
// the GLASS_DICTATION_MODEL override, then each directory
// with multilingual models before English-only ones.
QStringList findDictationModels() {
    QStringList models;
    const QString env = qEnvironmentVariable("GLASS_DICTATION_MODEL");
    if (!env.isEmpty() && QFile::exists(env)) models << env;
    const QStringList dirs = {
        QDir::homePath() + QStringLiteral("/.local/share/whisper"),
        QStringLiteral("/usr/share/whisper.cpp"),
        QStringLiteral("/usr/share/whisper")};
    for (const QString& dir : dirs) {
        const QStringList names = GlassDictation::modelCandidates(
            QDir(dir).entryList({QStringLiteral("ggml-*.bin")},
                                QDir::Files, QDir::Name));
        for (const QString& name : names)
            models << dir + QLatin1Char('/') + name;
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
} // namespace
bool TranslateBackend::dictationAvailable() const {
    return !QStandardPaths::findExecutable(
                GlassDictation::recorderCandidate()).isEmpty()
        && !QStandardPaths::findExecutable(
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
    const QString recorder = QStandardPaths::findExecutable(
        GlassDictation::recorderCandidate());
    const QString recogniser = QStandardPaths::findExecutable(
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
    m_dictationWav = QStandardPaths::writableLocation(
                         QStandardPaths::TempLocation)
        + QStringLiteral("/glass-translate-dictation-%1.wav")
              .arg(QCoreApplication::applicationPid());
    QFile::remove(m_dictationWav);
    const GlassDictation::Command cmd =
        GlassDictation::recordCommandFor(recorder, m_dictationWav);
    if (!cmd.isValid()) return false;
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
    const QString recogniser = QStandardPaths::findExecutable(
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
    proc->start(cmd.program, cmd.arguments);
    setDictationState(QStringLiteral("transcribing"));
}
