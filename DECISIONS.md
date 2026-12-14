
# 1. Odluke

## Klase poruke
-> dodati polje u okvir koje označava tip poruke

-> 3 klase, dovoljno 2 bita

## Uokviravanje, varijabilna duljina payload-a
    
-> prva ideja : polje za varijabilnu duljinu payload-a 2 klase poruka,
    maksimalna duljina 192B -> dovoljno 1 bajt
    
-> druga ideja : delimitacija okvira poznatim znakovima


- glavni problem kod uvođenja posebnog znaka za delimiter između
        okvira je da se može pojaviti u podacima
        
    -> prva ideja - enkodiranje svih podataka u poznati riječnik,
        npr base64 i koristiti neki znak izvan tog riječnika za oznaku kraja/početka

        - preveliki overhead, svakih 6 bitova se enkodira u printabilni bajt, 
        cca 33% povećanje, puno više od 5 bajtova po okviru za veće pakete
        
    -> druga ideja "escaping" odn. byte stuffing gdje se rezerviranom
        simbolu delimitacije u podacima dodaje neki prefiks i npr xor-a se simbol

        - također preveliki overhead, u najgorem slučaju svi bajtovi podataka
        su upravo taj simbol --> 100% povećanje
        
    -> treća ideja - Consistent overhead byte stuffing (COBS) - zamijeniti sve
        pojave rezerviranog znaka u podacima nekom drugom vrijednosti, npr udaljenost do sljedeće pojave rezerviranog znaka u originalnom nizu

        - overhead COBS-a:
          1 bajt na početku - udaljenost sljedećeg znaka
        zbog max 192 bajtova payload dovoljno i za sve ne-nule
    
    

> Odabir :  Razmatrao sam varijantu sa početnim delimiterom i poljem duljine i varijantu sa delimitere na oba kraja okvira. Ista je potrošnja uokviravanja. Odabrao sam dvije nule jer zbog jednostavnije implementacije prijemnika - ne treba dekodirati COBS da zna duljinu okvira. Varijanta sa završnim delimiterom nije zadovoljila dekodiranje nakon niza invalidnih byteova (harness 6).
Kompromis je što se stvarna duljina izračuna tek na kraju i nema deklarirane duljine za provjeru.
  
## Detektiranje 1- i 2-bitne greške 
- potreban zaštitni kod koji za najdulju moguću poruku ima Hammingovu udaljenost >= 3

- CRC kodovi pogodni za detekciju burst grešaka - za burst duljine \<= N bitova potreban polinom stupnja N
    
- koristio https://users.ece.cmu.edu/~koopman/crc/index.html kao referencu 

- izabrao CRC-14K/4.2 jer zadovoljava oba uvijeta Hammingova udaljenost = 4 za nizove do 8177 bitova i polinom stupnja 14
- najdulji zaštićeni niz je (192 + 1) × 8 = 1544 bita
- nisam išao s većim polinomom jer mi ovako ostaje 2 bita za pakiranje klase

- CRC se računa nad payload-om i bajtom (cls << 6) s ostalim nulama. To znači da uokvireni i COBS kodirani paket nije zaštićen CRC-om. Greška delimitera se implicitno detektira, ali je moguće da se jednobitna greška na žici na COBS bajtu translatira u višebitnu grešku. Harness to ne pokriva, ali treba uzeti u obzir iako je relativno mala vjerojatnost.

 