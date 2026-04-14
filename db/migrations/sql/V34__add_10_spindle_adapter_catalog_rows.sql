-- Добавляет 10 записей в public.spindle_adapter_catalog
-- Распределение по типам:
-- - extension: 2
-- - reducing_adapter: 2
-- - morse_sleeve: 2
-- - interface_to_interface_adapter: 2
-- - reduction_sleeve: 2

INSERT INTO public.spindle_adapter_catalog (
    name,
    child_type_id,
    adapter_type,
    manufacturer_code,
    coolant_through,
    max_rpm,
    runout_um,
    overall_length_mm,
    gauge_length_mm,
    body_diameter_mm,
    extension_length_mm,
    qty_on_stock,
    qty_in_use,
    notes,
    is_deleted
) VALUES
    ('Удлинитель HSK63A 80 мм', 24001, 'extension', 'EXT-HSK63A-80', true, 18000, 4.000, 80.000, 52.000, 38.000, 80.000, 5, 1, 'Удлинитель для увеличения вылета инструмента', false),
    ('Удлинитель BT40 120 мм', 24001, 'extension', 'EXT-BT40-120', true, 14000, 5.000, 120.000, 70.000, 42.000, 120.000, 4, 1, 'Удлинитель под тяжелую обработку с увеличенным вылетом', false),
    ('Переходник редукционный HSK63A D20-D12', 24002, 'reducing_adapter', 'RED-HSK63A-20-12', true, 16000, 4.000, 72.000, 45.000, 36.000, 30.000, 6, 2, 'Редукционный переходник с посадки 20 мм на 12 мм', false),
    ('Переходник редукционный BT40 D25-D16', 24002, 'reducing_adapter', 'RED-BT40-25-16', true, 14000, 5.000, 85.000, 55.000, 42.000, 35.000, 3, 1, 'Редукционный переходник для стандартной оснастки', false),
    ('Втулка Морзе MT3-MT2', 24003, 'morse_sleeve', 'MS-MT3-MT2', false, 6000, 8.000, 95.000, 60.000, 28.000, 20.000, 7, 1, 'Переходная втулка Морзе с КМ3 на КМ2', false),
    ('Втулка Морзе MT4-MT3', 24003, 'morse_sleeve', 'MS-MT4-MT3', false, 5000, 8.000, 118.000, 72.000, 36.000, 24.000, 5, 1, 'Переходная втулка Морзе с КМ4 на КМ3', false),
    ('Переходник HSK63A-Capto C6', 24004, 'interface_to_interface_adapter', 'IFA-HSK63A-C6', true, 15000, 4.000, 92.000, 58.000, 50.000, 28.000, 2, 0, 'Переходник между интерфейсами HSK и Capto', false),
    ('Переходник BT40-VDI40', 24004, 'interface_to_interface_adapter', 'IFA-BT40-VDI40', false, 12000, 6.000, 105.000, 64.000, 52.000, 32.000, 2, 0, 'Интерфейсный переходник для специальной оснастки', false),
    ('Втулка редукционная D20-D12', 24005, 'reduction_sleeve', 'RS-20-12', false, 10000, 6.000, 42.000, 24.000, 20.000, 18.000, 12, 2, 'Редукционная втулка для хвостовиков 12 мм', false),
    ('Втулка редукционная D25-D16', 24005, 'reduction_sleeve', 'RS-25-16', false, 9000, 6.000, 48.000, 28.000, 25.000, 20.000, 10, 2, 'Редукционная втулка для хвостовиков 16 мм', false);
