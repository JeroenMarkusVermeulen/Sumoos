(() => {
    const botASelect = document.getElementById('botASelect');
    const botBSelect = document.getElementById('botBSelect');
    if (!botASelect || !botBSelect) return;

    let scoreA = 0;
    let scoreB = 0;
    let elapsedSeconds = 0;
    let timerInterval = null;

    const timerDisplay = document.getElementById('matchTimerDisplay');
    const scoreADisplay = document.getElementById('scoreADisplay');
    const scoreBDisplay = document.getElementById('scoreBDisplay');
    const winTypeSelect = document.getElementById('winTypeSelect');
    const summaryText = document.getElementById('matchSummaryText');
    const saveMatchBtn = document.getElementById('saveMatchBtn');

    const hiddenWinner = document.getElementById('hiddenWinnerId');
    const hiddenLoser = document.getElementById('hiddenLoserId');
    const hiddenScore = document.getElementById('hiddenScore');
    const hiddenDuration = document.getElementById('hiddenDuration');
    const hiddenWinType = document.getElementById('hiddenWinType');

    function formatTimer(totalSec) {
        const mins = String(Math.floor(totalSec / 60)).padStart(2, '0');
        const secs = String(totalSec % 60).padStart(2, '0');
        return `${mins}:${secs}`;
    }

    function updateMatchState() {
        scoreADisplay.textContent = scoreA;
        scoreBDisplay.textContent = scoreB;

        const botAId = botASelect.value;
        const botBId = botBSelect.value;
        const botAName = botASelect.options[botASelect.selectedIndex].text;
        const botBName = botBSelect.options[botBSelect.selectedIndex].text;

        if (botAId === botBId) {
            summaryText.textContent = 'Select two different sumobots to record a match.';
            saveMatchBtn.disabled = true;
            return;
        }

        if (scoreA === scoreB) {
            summaryText.textContent = scoreA === 0
                ? 'Score at least 1 round to declare a winner.'
                : `Match tied (${scoreA} - ${scoreB}). Score another round to decide the winner.`;
            saveMatchBtn.disabled = true;
            return;
        }

        const aWins = scoreA > scoreB;
        const winnerName = aWins ? botAName : botBName;
        const scoreString = aWins ? `${scoreA} - ${scoreB}` : `${scoreB} - ${scoreA}`;

        hiddenWinner.value = aWins ? botAId : botBId;
        hiddenLoser.value = aWins ? botBId : botAId;
        hiddenScore.value = scoreString;
        hiddenDuration.value = Math.max(1, elapsedSeconds || 10);
        hiddenWinType.value = winTypeSelect.value;

        summaryText.textContent = `Winner: ${winnerName} (${scoreString})`;
        saveMatchBtn.disabled = false;
    }

    document.getElementById('timerStartBtn').addEventListener('click', () => {
        if (timerInterval) return;
        timerInterval = setInterval(() => {
            elapsedSeconds++;
            timerDisplay.textContent = formatTimer(elapsedSeconds);
            hiddenDuration.value = elapsedSeconds;
        }, 1000);
    });

    document.getElementById('timerPauseBtn').addEventListener('click', () => {
        clearInterval(timerInterval);
        timerInterval = null;
    });

    document.getElementById('timerResetBtn').addEventListener('click', () => {
        clearInterval(timerInterval);
        timerInterval = null;
        elapsedSeconds = 0;
        scoreA = 0;
        scoreB = 0;
        timerDisplay.textContent = '00:00';
        updateMatchState();
    });

    document.getElementById('addRoundA').addEventListener('click', () => {
        if (scoreA < 5) scoreA++;
        updateMatchState();
    });
    document.getElementById('subRoundA').addEventListener('click', () => {
        if (scoreA > 0) scoreA--;
        updateMatchState();
    });
    document.getElementById('addRoundB').addEventListener('click', () => {
        if (scoreB < 5) scoreB++;
        updateMatchState();
    });
    document.getElementById('subRoundB').addEventListener('click', () => {
        if (scoreB > 0) scoreB--;
        updateMatchState();
    });

    botASelect.addEventListener('change', updateMatchState);
    botBSelect.addEventListener('change', updateMatchState);
    winTypeSelect.addEventListener('change', updateMatchState);

    updateMatchState();
})();