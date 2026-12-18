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
