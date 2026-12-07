/* Compare muldiv (core/audio.c) avec l'arithmetique 64 bits de l'hote */
#include <stdio.h>
#include <stdlib.h>
#include "../core/audio.h"

int
main(void)
{
	long i, bad = 0;
	unsigned long a, b, c;
	srand(1);
	for(i = 0; i < 200000; i++) {
		a = (unsigned long)rand() << (rand() % 17) | (unsigned long)rand();
		b = (unsigned long)rand() << (rand() % 17) | (unsigned long)rand();
		c = ((unsigned long)rand() << (rand() % 17) | (unsigned long)rand()) | 1;
		a &= 0xffffffffUL;
		b &= 0xffffffffUL;
		c &= 0xffffffffUL;
		if((unsigned long long)a * b / c > 0xffffffffULL) continue; /* hors du domaine */
		if(muldiv(a, b, c) != (unsigned long)((unsigned long long)a * b / c)) {
			if(bad++ < 5) printf("fail %lu %lu %lu\n", a, b, c);
		}
	}
	/* cas des frontends */
	if(muldiv(44100, 0xf1a1c, 0x10000) != (unsigned long)(44100ULL * 0xf1a1c / 0x10000)) bad++;
	puts(bad ? "fail muldiv" : "pass muldiv");
	return bad != 0;
}
