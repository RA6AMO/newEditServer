-- V6: изображения деталей (1:N).
-- Взаимодействие:
-- - Требует существование public.details_catalog из V5 (detail_id FK).
-- - Проставляет/очищает details_catalog.image_preview через sync-триггер по slot='image_preview'.
CREATE TABLE IF NOT EXISTS public.detail_images (
    -- id: первичный ключ изображения
    id BIGSERIAL PRIMARY KEY,

    -- detail_id: ссылка на деталь (1 деталь -> N изображений)
    -- hard delete родителя блокируется, пока есть дети
    detail_id BIGINT NOT NULL REFERENCES public.details_catalog(id) ON DELETE RESTRICT,

    -- slot: имя колонки в details_catalog, к которой относится изображение (например: 'image_preview')
    slot TEXT NOT NULL,

    -- big: большое изображение (оригинал)
    big_bucket TEXT NULL,
    big_object_key TEXT NULL,
    big_mime_type TEXT NULL,
    big_size_bytes BIGINT NULL,

    -- small: маленькое изображение (превью, копия большого)
    small_bucket TEXT NULL,
    small_object_key TEXT NULL,
    small_mime_type TEXT NULL,
    small_size_bytes BIGINT NULL,



    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    -- на текущем этапе в details_catalog поддерживается только image_preview
    CONSTRAINT detail_images_slot_allowed_chk
      CHECK (slot IN ('image_preview'))
);

-- один активный image_* слот на деталь
CREATE UNIQUE INDEX IF NOT EXISTS ux_detail_images_detail_slot_active
    ON public.detail_images (detail_id, slot)
    WHERE is_deleted = false;

-- FK: image_preview -> detail_images.id
ALTER TABLE public.details_catalog
  ADD CONSTRAINT details_catalog_image_preview_fk
  FOREIGN KEY (image_preview)
  REFERENCES public.detail_images(id)
  ON DELETE SET NULL;

CREATE INDEX IF NOT EXISTS idx_detail_images_detail_id
    ON public.detail_images (detail_id);

CREATE INDEX IF NOT EXISTS idx_detail_images_detail_id_slot
    ON public.detail_images (detail_id, slot);

CREATE INDEX IF NOT EXISTS idx_detail_images_soft_delete
    ON public.detail_images (is_deleted, deleted_at);

-- Trigger function: sync_detail_images_to_catalog
-- Что делает:
-- - AFTER INSERT:
--   если изображение активное (is_deleted=false), записывает NEW.id в колонку details_catalog.<slot>
--   для детали NEW.detail_id (обычно slot='image_preview').
-- - AFTER UPDATE:
--   при смене detail_id/slot/is_deleted очищает старую ссылку (если она указывала на OLD.id),
--   затем, если запись активна, выставляет новую ссылку в details_catalog.<slot>.
-- - AFTER DELETE:
--   очищает ссылку details_catalog.<slot>, если она указывала на удаленную запись OLD.id.
-- Зачем нужен:
-- - Держит denormalized-указатель image_* в карточке детали в актуальном состоянии.
CREATE OR REPLACE FUNCTION public.sync_detail_images_to_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.details_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.detail_id;
    END IF;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'UPDATE') THEN
    IF (NEW.detail_id <> OLD.detail_id) OR (NEW.slot <> OLD.slot) OR (NEW.is_deleted <> OLD.is_deleted) THEN
      EXECUTE format('UPDATE public.details_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
        USING OLD.detail_id, OLD.id;
    END IF;

    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.details_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.detail_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    EXECUTE format('UPDATE public.details_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
      USING OLD.detail_id, OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_detail_images_to_catalog ON public.detail_images;

-- Trigger: trg_sync_detail_images_to_catalog
-- Точка срабатывания: AFTER INSERT OR UPDATE OR DELETE ON public.detail_images
-- Назначение:
-- - Автоматически синхронизирует ссылочное поле image_* в details_catalog
--   при любом жизненном цикле записи в detail_images.
CREATE TRIGGER trg_sync_detail_images_to_catalog
AFTER INSERT OR UPDATE OR DELETE ON public.detail_images
FOR EACH ROW
EXECUTE FUNCTION public.sync_detail_images_to_catalog();

-- Trigger function: prevent_restore_when_parent_deleted_detail_images
-- Что делает:
-- - BEFORE UPDATE OF is_deleted, deleted_at на detail_images
--   запрещает restore (is_deleted=false), если родитель details_catalog помечен is_deleted=true.
CREATE OR REPLACE FUNCTION public.prevent_restore_when_parent_deleted_detail_images()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF NEW.is_deleted = false AND (OLD.is_deleted = true OR OLD.deleted_at IS NOT NULL) THEN
    IF EXISTS (
      SELECT 1 FROM public.details_catalog d
      WHERE d.id = NEW.detail_id AND d.is_deleted = true
    ) THEN
      RAISE EXCEPTION 'Cannot restore detail_images: parent details_catalog(id=%) is soft-deleted. Restore parent first.', NEW.detail_id;
    END IF;
  END IF;
  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_prevent_restore_when_parent_deleted_detail_images ON public.detail_images;

CREATE TRIGGER trg_prevent_restore_when_parent_deleted_detail_images
BEFORE UPDATE OF is_deleted, deleted_at ON public.detail_images
FOR EACH ROW
EXECUTE FUNCTION public.prevent_restore_when_parent_deleted_detail_images();
