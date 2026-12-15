# Tối ưu chuỗi phép tính số nguyên

Cho một dãy số nguyên dương và một tập giá trị đích. Tìm chuỗi phép tính ngắn nhất tạo được tất cả các đích. Có thể dùng lại kết quả trung gian.

Ví dụ, từ 2 và 3 cần tạo 5, 15, 25 và 40. Tính 5 = 2 + 3, 15 = 5 × 3, 25 = 5 × 5, rồi 40 = 15 + 25. Bốn bước là tối ưu vì mỗi bước chỉ tạo một giá trị và cả bốn đích đều mới.

## Chạy trên macOS

Cần Python 3.9 trở lên. Để biên dịch C++17 và C11, cài Command Line Tools bằng `xcode-select --install` nếu máy chưa có. Chờ cài xong rồi mở Terminal.

```sh
git clone https://github.com/kidogb/optimize.git
cd optimize
sh run.sh
```

Nếu dùng ZIP, mở Terminal tại thư mục đã giải nén và chạy `sh run.sh`. Script kiểm tra hai bộ lời giải, chạy kiểm thử, biên dịch cho kiến trúc máy hiện tại (Apple Silicon hoặc Intel), giải hai ví dụ rồi xác minh lại `demo.jsonl`. Lần chạy sau sẽ ghi đè tệp demo.

## Kiểm chứng độc lập

Chỉ cần thư viện chuẩn Python. Không cần biên dịch hay cài thư viện ngoài.

```sh
python3 verify.py
python3 -m unittest -v
```

| Tệp | Số bài | Tổng số phép |
| --- | ---: | ---: |
| reference.jsonl | 1.000 | 124.492 |
| constructed.jsonl | 1.000 | 143.248 |

`verify.py` kiểm tra SHA-256 của `inputs.jsonl`, đối chiếu đầu vào theo thứ tự từng dòng, mô phỏng từng lệnh và đếm tổng số phép. Khi có lỗi, chương trình trả mã thoát khác 0. Hai tệp trên là các lời giải lưu sẵn. Phép kiểm tra xác nhận tính hợp lệ và độ dài, không chứng minh tối ưu toàn cục.

## Thử nghiệm sau khi biên dịch

Rút ngắn lời giải có sẵn và kiểm tra lại kết quả.

```sh
python3 solve.py reference.jsonl --jobs 4 --rounds 1 --seconds 0.08 -o improved.jsonl
python3 verify.py improved.jsonl
```

Dựng lại từ đầu trên toàn bộ dữ liệu.

```sh
python3 solve.py inputs.jsonl --jobs 4 -o fresh.jsonl
python3 verify.py fresh.jsonl
```

Bộ giải thử phân tích các tích có thừa số chung, dựng đồ thị phép tính, phân bổ thanh ghi và thay thế các đoạn tính toán. Khi có trường `program`, bộ giải dùng chuỗi đó làm điểm xuất phát. Tham số `--seconds` giới hạn thời gian tìm kiếm lân cận mỗi bài mỗi vòng. Các bước khác có thể mất thêm thời gian. Kết quả tìm kiếm có thể khác giữa các máy và không bảo đảm tái tạo các tổng đã lưu.

## Dữ liệu

Mỗi dòng JSONL chứa một bài. Trường `program` chỉ có trong lời giải.

```json
{"start":[2,3],"targets":[5,15,25,40],"limit":1000,"program":[["+",0,1,2],["*",2,1,3],["*",2,2,4],["+",3,4,5]]}
```

- 48 thanh ghi đánh số từ 0. Nạp `start` vào các thanh ghi đầu, các thanh ghi khác chưa có giá trị.
- Mỗi lệnh `[op,i,j,d]` đọc hai thanh ghi i, j rồi ghi kết quả vào d. Cho phép cộng, trừ, nhân và chia hết. Kết quả phải nằm trong [1, limit].
- Đích đã xuất hiện vẫn được tính sau khi ghi đè. Mỗi bài tối đa 4.096 lệnh.
- `limit` từ 2 đến 10^18. Có 1–32 đích và 1–12 số ban đầu khi dựng mới, tối đa 48 số ban đầu khi kiểm tra.
- Với dữ liệu riêng, chạy `python3 verify.py demo.jsonl --inputs examples.jsonl` và thay hai tên tệp tương ứng.

## Tùy chọn SAT

```sh
python3 -m venv .venv
.venv/bin/python -m pip install python-sat
.venv/bin/python solve.py examples.jsonl --sat --jobs 1 -o sat.jsonl
python3 verify.py sat.jsonl --inputs examples.jsonl
```
