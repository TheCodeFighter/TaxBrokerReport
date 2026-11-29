#!/bin/sh
# Writes a generated Trade Republic export: <rows> rows of buys, sales, dividends and interest,
# deterministic for a given row count, ending on 2024-12-31. Amounts are in cents (integers only).
# <number> is 0 for the large workload and 1 to 16 for the files of the multi workload, each with
# its own instruments (XX<nn>001...) and transaction IDs. POSIX sh and awk only, so the macOS awk
# and the gawk of Git for Windows run it too. Synthetic data only.
#
# Usage: profile_input.sh <file> <rows> <number>
set -eu

if [ "$#" -ne 3 ]; then
    echo "Usage: profile_input.sh <file> <rows> <number>" >&2
    exit 2
fi

file="$1"
rows="$2"
number="$3"

case "$rows" in
    '' | *[!0-9]*)
        echo "rows must be a whole number." >&2
        exit 2
        ;;
esac

case "$number" in
    '' | *[!0-9]*)
        echo "number must be a whole number." >&2
        exit 2
        ;;
esac

awk -v rows="$rows" -v number="$number" '
function civil(z,   era, doe, yoe, y, doy, mp, d, m) {
    z += 719468
    era = int(z / 146097)
    doe = z - era * 146097
    yoe = int((doe - int(doe / 1460) + int(doe / 36524) - int(doe / 146096)) / 365)
    y = yoe + era * 400
    doy = doe - (365 * yoe + int(yoe / 4) - int(yoe / 100))
    mp = int((5 * doy + 2) / 153)
    d = doy - int((153 * mp + 2) / 5) + 1
    m = mp < 10 ? mp + 3 : mp - 9
    if (m <= 2) y++
    return sprintf("%04d-%02d-%02d", y, m, d)
}
function money(cents,   sign) {
    sign = cents < 0 ? "-" : ""
    if (cents < 0) cents = -cents
    return sprintf("%s%d.%02d", sign, int(cents / 100), cents % 100)
}
BEGIN {
    # The rows end on the last weekday of 2024 (day number 20088, a Tuesday), 20 rows a weekday,
    # so the year of the report is always 2024 and a bigger file only adds history.
    weekdays = int((rows + 19) / 20)
    day = 20088
    for (w = weekdays - 1; w >= 0; w--) {
        while ((day + 4) % 7 == 0 || (day + 4) % 7 == 6) day--
        days[w] = day
        day--
    }
    split("US0378331005 US0594603039 US4781601046 SI0031102120", isins, " ")
    print "datetime,date,account_type,category,type,asset_class,name,symbol,shares,price,amount,fee,tax,currency,original_amount,original_currency,fx_rate,description,transaction_id,counterparty_name,counterparty_iban,payment_reference,mcc_code"
    for (row = 0; row < rows; row++) {
        weekday = int(row / 20)
        slot = row % 20
        date = civil(days[weekday])
        stock = (weekday * 20 + slot) % 40
        isin = sprintf("XX%02d001%05d", number, stock + 1)
        name = "Synthetic Stock " (stock + 1)
        cents = 1000 + weekday
        stamp = sprintf("%sT09:00:%02dZ", date, slot)
        id = number == 0 ? "profile-" (row + 1) : "profile-" number "-" (row + 1)

        if (slot == 19) {
            if (weekday % 2 == 0) {
                dividends++
                isin = isins[dividends % 4 + 1]
                printf "%s,%s,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Payer,%s,,,5.00,,,EUR,,,,,%s,,,,\n", stamp, date, isin, id
            } else {
                printf "%s,%s,DEFAULT,CASH,INTEREST_PAYMENT,,,,,,0.10,,,EUR,,,,Synthetic bank interest,%s,,,,\n", stamp, date, id
            }
        } else if (slot >= 14 && hold[stock] >= 3) {
            hold[stock] -= 3
            printf "%s,%s,DEFAULT,TRADING,SELL,STOCK,%s,%s,-3,%s,%s,,,EUR,,,,,%s,,,,\n", stamp, date, name, isin, money(cents), money(3 * cents), id
        } else {
            hold[stock] += 10
            printf "%s,%s,DEFAULT,TRADING,BUY,STOCK,%s,%s,10,%s,%s,,,EUR,,,,,%s,,,,\n", stamp, date, name, isin, money(cents), money(-10 * cents), id
        }
    }
}' > "$file"
